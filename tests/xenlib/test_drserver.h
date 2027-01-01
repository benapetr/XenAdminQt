/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef TEST_DRSERVER_H
#define TEST_DRSERVER_H

#include "test_transportserver.h"
#include "xenlib/xencache.h"
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QStringList>
#include <QThread>

/*!
 * \brief A pool to recover to, and the mirrored storage of another pool
 *
 * It follows what xapi does: a DR_task attaches SRs and takes back those that nobody uses, the configuration of the
 * other pool is a second database with its own session, and recovering copies a VM from there.
 *
 * The other pool, "Primary", has the vApp "shop" (VMs "web" and "db", on the SR "data") and the VM "mail" (on "data"
 * and "mails"). Its configuration is on "data". Both SRs are on Fibre Channel, as the devices scsi-data and scsi-mails.
 */
class DrServer
{
    public:
        using Table = QMap<QString, QJsonObject>;
        using Database = QMap<QString, Table>; // lower case class -> ref -> record

        TransportTestServer api;
        Database pool;    //!< Guarded by mutex, as all that follows
        Database primary;
        QStringList calls; //!< Those that change something, with their main argument
        QMap<QString, QJsonArray> failures; //!< Method, or "method ref" -> error
        int openDatabases = 0;
        int recoverDelay = 0; //!< How long the call takes that recovers something, in ms
        QStringList complaints; //!< Calls that a real server would not have understood
        QMutex mutex;

        DrServer(const QString& cert, const QString& key) : api(cert, key, {TransportTestServer::Login})
        {
            this->api.setKeepAlive();
            this->api.setHandler([this](const QString& method, const QJsonArray& params, QJsonValue& answer)
            {
                if (method == "event.from")
                    return this->events(params.at(2).toString(), answer);
                if (method.endsWith(".recover"))
                    QThread::msleep(this->recoverDelay);
                QMutexLocker locker(&this->mutex);
                QJsonArray error = this->failures.value(method + " " + params.at(1).toString(), this->failures.value(method));
                if (error.isEmpty())
                {
                    answer = QJsonValue(QJsonValue::Null);
                    error = this->handle(method, params, answer);
                }
                if (!error.isEmpty())
                    answer = QJsonObject{{"api_error", error}};
                return true;
            });

            this->pool["pool"]["OpaqueRef:pool"] = {{"uuid", "u-pool"}, {"name_label", "Secondary"}, {"master", "OpaqueRef:h1"}, {"ha_enabled", false}};
            this->pool["host"]["OpaqueRef:h1"] = {{"uuid", "u-h1"}, {"name_label", "one"}, {"address", "127.0.0.1"}, {"metrics", "OpaqueRef:hm1"}, {"enabled", true}};
            this->pool["host"]["OpaqueRef:h2"] = {{"uuid", "u-h2"}, {"name_label", "two"}, {"address", "127.1"}, {"metrics", "OpaqueRef:hm2"}, {"enabled", true}};
            this->pool["host_metrics"]["OpaqueRef:hm1"] = {{"live", true}};
            this->pool["host_metrics"]["OpaqueRef:hm2"] = {{"live", true}};

            this->primary["pool"]["OpaqueRef:Ppool"] = {{"uuid", "u-primary"}, {"name_label", "Primary"}, {"master", "OpaqueRef:Phost"}};
            this->primary["host"]["OpaqueRef:Phost"] = {{"uuid", "u-phost"}, {"name_label", "phost"}};
            for (const QString& sr : {"data", "mails"})
            {
                this->primary["sr"]["OpaqueRef:P" + sr] = {{"uuid", "u-" + sr}, {"name_label", sr}, {"type", "lvmohba"}, {"shared", true}, {"PBDs", QJsonArray{"OpaqueRef:Ppbd-" + sr}}};
                this->primary["pbd"]["OpaqueRef:Ppbd-" + sr] = {{"device_config", QJsonObject{{"SCSIid", "scsi-" + sr}}}};
            }
            this->primary["vm_appliance"]["OpaqueRef:Pshop"] = {{"uuid", "u-shop"}, {"name_label", "shop"}, {"VMs", QJsonArray{"OpaqueRef:Pweb", "OpaqueRef:Pdb"}}};
            for (const QString& name : {"web", "db", "mail", "template", "dom0", "snapshot"})
            {
                this->primary["vm"]["OpaqueRef:P" + name] = {{"uuid", "u-" + name}, {"name_label", name}, {"version", 5}, {"is_a_template", name == "template" || name == "snapshot"},
                    {"is_a_snapshot", name == "snapshot"}, {"is_control_domain", name == "dom0"}, {"appliance", name == "web" || name == "db" ? "OpaqueRef:Pshop" : "OpaqueRef:NULL"},
                    {"test_srs", name == "mail" ? QJsonArray{"data", "mails"} : QJsonArray{"data"}}};
            }
        }

        void set(const QString& type, const QString& ref, const QJsonObject& changes)
        {
            QJsonObject& record = this->pool[type][ref];
            for (auto it = changes.constBegin(); it != changes.constEnd(); ++it)
                record[it.key()] = it.value();
            this->m_events.append(QJsonObject{{"class", type}, {"operation", "mod"}, {"ref", ref}, {"snapshot", record}});
        }

        void remove(const QString& type, const QString& ref)
        {
            this->pool[type].remove(ref);
            this->m_events.append(QJsonObject{{"class", type}, {"operation", "del"}, {"ref", ref}});
        }

        //! As the storage is attached by a DR_task, or by the user
        void attach(const QString& name, const QString& drTask = "OpaqueRef:NULL", const QString& type = "lvmohba")
        {
            const QString sr = "OpaqueRef:sr-" + name;
            QJsonArray pbds, vdis;
            for (const QString& host : {"h1", "h2"})
            {
                const QString pbd = "OpaqueRef:pbd-" + name + "-" + host;
                pbds.append(pbd);
                this->set("pbd", pbd, {{"SR", sr}, {"host", "OpaqueRef:" + host}, {"currently_attached", true}, {"device_config", QJsonObject{{"SCSIid", "scsi-" + name}}}});
            }
            if (name == "data")
            {
                vdis.append("OpaqueRef:vdi-meta");
                this->set("vdi", "OpaqueRef:vdi-meta", {{"uuid", "u-meta"}, {"name_label", "Metadata for DR"}, {"type", "metadata"}, {"metadata_latest", true}, {"SR", sr}, {"VBDs", QJsonArray()}});
            }
            this->set("sr", sr, {{"uuid", "u-" + name}, {"name_label", name}, {"name_description", ""}, {"type", type}, {"shared", true}, {"introduced_by", drTask},
                                 {"PBDs", pbds}, {"VDIs", vdis}, {"allowed_operations", QJsonArray{"scan"}}});
        }

        void fillCache(XenCache* cache)
        {
            QMutexLocker locker(&this->mutex);
            for (auto type = this->pool.constBegin(); type != this->pool.constEnd(); ++type)
            {
                for (const QString& gone : cache->GetAllRefs(XenObjectTypeFromString(type.key())))
                {
                    if (!type.value().contains(gone))
                        cache->Remove(XenObjectTypeFromString(type.key()), gone);
                }
                for (auto it = type.value().constBegin(); it != type.value().constEnd(); ++it)
                    cache->Update(XenObjectTypeFromString(type.key()), it.key(), it.value().toVariantMap());
            }
        }

        //! The VMs, vApps and SRs that the pool has, with the power state
        QString state()
        {
            QMutexLocker locker(&this->mutex);
            QStringList result;
            for (const QString& type : {"sr", "vm_appliance", "vm"})
            {
                for (const QJsonObject& record : this->pool[type])
                    result << QString("%1 %2 %3").arg(type, record["name_label"].toString(), record["power_state"].toString()).trimmed();
            }
            return result.join(", ");
        }

        QStringList takeCalls()
        {
            QMutexLocker locker(&this->mutex);
            const QStringList result = this->calls;
            this->calls.clear();
            return result;
        }

    private:
        QJsonArray m_events;
        QMap<QString, QJsonObject> m_tasks;
        int m_counter = 0;

        bool events(const QString& token, QJsonValue& answer)
        {
            QJsonArray events;
            for (int i = 0; i < 20 && events.isEmpty(); ++i)
            {
                {
                    QMutexLocker locker(&this->mutex);
                    if (token.isEmpty())
                    {
                        for (auto type = this->pool.constBegin(); type != this->pool.constEnd(); ++type)
                        {
                            for (auto it = type.value().constBegin(); it != type.value().constEnd(); ++it)
                                events.append(QJsonObject{{"class", type.key()}, {"operation", "add"}, {"ref", it.key()}, {"snapshot", it.value()}});
                        }
                    } else
                    {
                        events = this->m_events;
                    }
                    this->m_events = QJsonArray();
                }
                if (events.isEmpty())
                    QThread::msleep(20);
            }
            answer = QJsonObject{{"events", events}, {"token", "1"}};
            return true;
        }

        QString task(const QJsonArray& error, const QString& result = QString())
        {
            const QString ref = QString("OpaqueRef:task%1").arg(++this->m_counter);
            this->m_tasks[ref] = {{"status", error.isEmpty() ? "success" : "failure"}, {"progress", 1.0}, {"error_info", error}, {"result", result}};
            return ref;
        }

        static QString byUuid(const Table& table, const QString& uuid)
        {
            for (auto it = table.constBegin(); it != table.constEnd(); ++it)
            {
                if (it.value()["uuid"].toString() == uuid)
                    return it.key();
            }
            return QString();
        }

        //! The SRs of the other pool that a VM or a vApp needs and that are not attached here
        QJsonArray missingSrs(const QString& ref)
        {
            QStringList names;
            const QJsonArray vms = ref == "OpaqueRef:Pshop" ? this->primary["vm_appliance"][ref]["VMs"].toArray() : QJsonArray{ref};
            for (const QJsonValue& vm : vms)
            {
                for (const QJsonValue& sr : this->primary["vm"][vm.toString()]["test_srs"].toArray())
                {
                    bool attached = false;
                    for (const QJsonValue& pbd : this->pool["sr"].value("OpaqueRef:sr-" + sr.toString())["PBDs"].toArray())
                        attached = attached || this->pool["pbd"].value(pbd.toString())["currently_attached"].toBool();
                    if (!attached && !names.contains(sr.toString()))
                        names.append(sr.toString());
                }
            }
            QJsonArray result;
            for (const QString& name : names)
                result.append("OpaqueRef:P" + name);
            return result;
        }

        QJsonArray assertCanBeRecovered(const QString& ref)
        {
            const QJsonArray missing = this->missingSrs(ref);
            if (missing.isEmpty())
                return {};
            // An SR that is only not attached is named as this pool knows it
            const QString own = missing.first().toString().replace("OpaqueRef:P", "OpaqueRef:sr-");
            return {"VM_REQUIRES_SR", ref, this->pool["sr"].contains(own) ? QJsonValue(own) : missing.first()};
        }

        void recoverVm(const QString& ref, const QString& appliance)
        {
            QJsonObject record = this->primary["vm"][ref];
            for (const QJsonValue& sr : record["test_srs"].toArray())
                this->set("sr", "OpaqueRef:sr-" + sr.toString(), {{"introduced_by", "OpaqueRef:NULL"}});
            const QString old = byUuid(this->pool["vm"], record["uuid"].toString());
            if (!old.isEmpty())
                this->remove("vm", old);
            record["power_state"] = record["name_label"] == "db" ? "Suspended" : "Halted";
            record["version"] = record["version"].toInt() + 1;
            record["appliance"] = appliance;
            record["snapshots"] = record["name_label"] == "mail" ? QJsonArray{"OpaqueRef:snap"} : QJsonArray();
            record["allowed_operations"] = QJsonArray{"start"};
            if (record["name_label"] == "mail")
                this->set("vm", "OpaqueRef:snap", {{"uuid", "u-snap"}, {"name_label", "snap"}, {"is_a_snapshot", true}, {"is_a_template", true}, {"power_state", "Suspended"}, {"snapshots", QJsonArray()}});
            this->set("vm", QString("OpaqueRef:vm-%1-%2").arg(record["name_label"].toString()).arg(++this->m_counter), record);
        }

        QJsonArray recover(const QString& ref)
        {
            const QJsonArray error = this->assertCanBeRecovered(ref);
            if (!error.isEmpty())
                return error;
            if (ref != "OpaqueRef:Pshop")
            {
                this->recoverVm(ref, "OpaqueRef:NULL");
                return {};
            }
            this->recoverVm("OpaqueRef:Pweb", "OpaqueRef:shop");
            this->recoverVm("OpaqueRef:Pdb", "OpaqueRef:shop");
            QJsonArray vms;
            for (auto it = this->pool["vm"].constBegin(); it != this->pool["vm"].constEnd(); ++it)
            {
                if (it.value()["appliance"] == "OpaqueRef:shop")
                    vms.append(it.key());
            }
            this->set("vm_appliance", "OpaqueRef:shop", {{"uuid", "u-shop"}, {"name_label", "shop"}, {"VMs", vms}, {"allowed_operations", QJsonArray{"start"}}});
            return {};
        }

        static QString probeResult(const QString& name)
        {
            return QString("<?xml version=\"1.0\" ?><SRlist><SR><UUID>u-%1</UUID><name_label>%1</name_label><name_description>mirror</name_description>"
                           "<pool_metadata_detected>%2</pool_metadata_detected></SR></SRlist>").arg(name, name == "data" ? "true" : "false");
        }

        QJsonArray handle(const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString session = params.at(0).toString();
            const QString ref = params.at(1).toString();
            const bool foreign = session == "OpaqueRef:database";
            Database& database = foreign ? this->primary : this->pool;
            const QString type = method.section('.', 0, 0).toLower();
            const QString name = method.section('.', 1);

            if (method == "session.login_with_password")
                answer = "OpaqueRef:session";
            else if (method == "session.logout")
                this->openDatabases -= foreign ? 1 : 0;
            else if (method == "session.get_this_host")
                answer = "OpaqueRef:h1";
            else if (method == "session.get_is_local_superuser")
                answer = true;
            else if (type == "session")
                return {};
            else if (type == "task")
            {
                if (name == "get_record" && !this->m_tasks.contains(ref))
                    return {"HANDLE_INVALID", "task", ref};
                if (name == "get_record")
                    answer = this->m_tasks[ref];
            } else if (name == "get_all_records")
            {
                QJsonObject all;
                for (auto it = database[type].constBegin(); it != database[type].constEnd(); ++it)
                    all[it.key()] = it.value();
                answer = all;
            } else if (name == "get_all")
            {
                answer = QJsonArray::fromStringList(database[type].keys());
            } else if (method == "VDI.get_all_records_where")
            {
                if (ref != "field \"type\" = \"metadata\"")
                    this->complaints << method + " " + ref;
                QJsonObject all;
                for (auto it = this->pool["vdi"].constBegin(); it != this->pool["vdi"].constEnd(); ++it)
                {
                    if (it.value()["type"] == "metadata")
                        all[it.key()] = it.value();
                }
                answer = all;
            } else if (name == "get_by_uuid")
            {
                answer = byUuid(database[type], ref);
                if (answer.toString().isEmpty())
                    return {"UUID_INVALID", type, ref};
            } else if (foreign && (name == "assert_can_be_recovered" || name == "get_SRs_required_for_recovery"))
            {
                if (params.at(2).toString() != "OpaqueRef:session")
                    this->complaints << method + " without the session of the pool";
                if (name == "assert_can_be_recovered")
                    return this->assertCanBeRecovered(ref);
                answer = this->missingSrs(ref);
            } else if (foreign && (method == "Async.VM.recover" || method == "Async.VM_appliance.recover"))
            {
                this->calls << "recover " + ref;
                if (params.size() != 4 || params.at(2).toString() != "OpaqueRef:session" || !params.at(3).toBool())
                    this->complaints << method + " with wrong arguments";
                answer = this->task(this->failures.contains("recover " + ref) ? this->failures["recover " + ref] : this->recover(ref));
            } else if (database[type].contains(ref) && name == "get_record")
                answer = database[type][ref];
            else if (database[type].contains(ref) && name.startsWith("get_") && database[type][ref].contains(name.mid(4)))
                answer = database[type][ref][name.mid(4)];
            else if (name.startsWith("get_") && !method.startsWith("Async.") && database.contains(type))
                return {"HANDLE_INVALID", type, ref};
            else if (method == "VDI.open_database")
            {
                ++this->openDatabases;
                answer = "OpaqueRef:database";
            } else if (method == "Async.DR_task.create")
            {
                const QString device = params.at(2).toObject()["SCSIid"].toString().mid(5);
                const QJsonArray whitelist = params.at(3).toArray();
                this->calls << QString("DR_task.create %1 %2").arg(ref, device);
                const QString task = QString("OpaqueRef:dr%1").arg(++this->m_counter);
                QJsonArray introduced;
                if (whitelist.contains("u-" + device) && !this->pool["sr"].contains("OpaqueRef:sr-" + device))
                {
                    this->attach(device, task);
                    introduced.append("OpaqueRef:sr-" + device);
                }
                this->pool["dr_task"][task] = {{"introduced_SRs", introduced}};
                answer = this->task({}, "<value>" + task + "</value>");
            } else if (method == "DR_task.destroy")
            {
                this->calls << method + " " + ref;
                for (const QString& sr : this->pool["sr"].keys())
                {
                    if (this->pool["sr"][sr]["introduced_by"].toString() == ref)
                        this->forget(sr);
                }
                this->pool["dr_task"].remove(ref);
            } else if (method.endsWith("SR.probe") && params.at(3).toString() == "lvmoiscsi" && !params.at(2).toObject().contains("SCSIid"))
            {
                // The storage driver lists what there is if a parameter is missing
                QJsonArray error{"SR_BACKEND_FAILURE_107", "", "missing", "<?xml version=\"1.0\" ?><iscsi-target><LUN><LUNid>0</LUNid><SCSIid>scsi-data</SCSIid></LUN>"
                                                                          "<LUN><LUNid>1</LUNid><size>1024</size><SCSIid>scsi-mails</SCSIid></LUN></iscsi-target>"};
                if (!params.at(2).toObject().contains("targetIQN"))
                    error = {"SR_BACKEND_FAILURE_96", "", "missing", "<?xml version=\"1.0\" ?><iscsi-target-iqns><TGT><Index>0</Index><IPAddress>10.0.0.1</IPAddress><TargetIQN>iqn.a</TargetIQN></TGT></iscsi-target-iqns>"};
                if (!method.startsWith("Async."))
                    return error;
                answer = this->task(error);
            } else if (method == "Async.SR.probe")
            {
                const QString device = params.at(2).toObject()["SCSIid"].toString().mid(5);
                if (device.isEmpty())
                {
                    QString list;
                    for (const QString& id : {"scsi-data", "scsi-mails", "scsi-other", "scsi-data"})
                        list += "<BlockDevice><path>/dev/x</path><SCSIid>" + id + "</SCSIid></BlockDevice>";
                    answer = this->task({"SR_BACKEND_FAILURE_107", "", "The SCSIid parameter is missing", "<?xml version=\"1.0\" ?>\n<Devlist>" + list + "</Devlist>"});
                } else if (params.at(4).toObject()["metadata"].toString() != "true")
                {
                    this->complaints << "a probe that doesn't ask for metadata";
                } else
                {
                    answer = this->task(device == "other" ? QJsonArray{"SR_BACKEND_FAILURE_1", "", "Something else is on it"} : QJsonArray(), probeResult(device));
                }
            } else if (method == "SR.assert_supports_database_replication")
            {
                if (this->pool["sr"][ref]["type"].toString() != "lvmohba")
                    return {"SR_OPERATION_NOT_SUPPORTED", ref};
            } else if (method == "SR.enable_database_replication" || method == "SR.disable_database_replication")
                this->calls << method + " " + ref;
            else if (method == "Async.VM.start" || method == "Async.VM_appliance.start")
            {
                const bool paused = params.at(2).toBool();
                this->calls << QString("%1 %2%3").arg(method.mid(6), ref, paused ? " paused" : "");
                const QStringList vms = type == "async" && method.contains("appliance") ? this->pool["vm_appliance"][ref]["VMs"].toVariant().toStringList() : QStringList{ref};
                for (const QString& vm : vms)
                    this->set("vm", vm, {{"power_state", paused ? "Paused" : "Running"}});
                answer = this->task({});
            } else if (method == "VM.hard_shutdown" || method == "Async.VM.hard_shutdown" || method == "Async.VM.clean_shutdown" || method == "VM.power_state_reset")
            {
                this->calls << method + " " + ref;
                this->set("vm", ref, {{"power_state", "Halted"}});
                if (method.startsWith("Async."))
                    answer = this->task({});
            } else if (method == "Async.VM_appliance.shutdown" || method == "Async.VM_appliance.hard_shutdown")
            {
                this->calls << method + " " + ref;
                for (const QJsonValue& vm : this->pool["vm_appliance"][ref]["VMs"].toArray())
                    this->set("vm", vm.toString(), {{"power_state", "Halted"}});
                answer = this->task({});
            } else if (method == "VM.destroy")
            {
                this->calls << method + " " + ref;
                if (this->pool["vm"][ref]["power_state"].toString() != "Halted")
                    return {"VM_BAD_POWER_STATE", ref, "halted", "other"};
                this->remove("vm", ref);
            } else if (method == "VM_appliance.destroy")
            {
                this->calls << method + " " + ref;
                this->remove("vm_appliance", ref);
            } else if (method == "PBD.unplug" || method == "Async.PBD.plug")
            {
                this->calls << method + " " + ref;
                this->set("pbd", ref, {{"currently_attached", method != "PBD.unplug"}});
                if (method != "PBD.unplug")
                    answer = this->task({});
            } else if (method == "SR.forget")
            {
                this->calls << method + " " + ref;
                for (const QJsonValue& pbd : this->pool["sr"][ref]["PBDs"].toArray())
                {
                    if (this->pool["pbd"][pbd.toString()]["currently_attached"].toBool())
                        return {"SR_HAS_PBD", ref};
                }
                this->forget(ref);
            } else if (method == "Async.pool.disable_ha" || method == "Async.pool.enable_ha")
            {
                this->calls << method + " " + QString::fromUtf8(QJsonDocument(params.at(1).toArray()).toJson(QJsonDocument::Compact));
                this->set("pool", "OpaqueRef:pool", {{"ha_enabled", method.endsWith("enable_ha")}});
                answer = this->task({});
            }
            return {};
        }

        void forget(const QString& sr)
        {
            for (const QJsonValue& pbd : this->pool["sr"][sr]["PBDs"].toArray())
                this->remove("pbd", pbd.toString());
            for (const QJsonValue& vdi : this->pool["sr"][sr]["VDIs"].toArray())
                this->remove("vdi", vdi.toString());
            this->remove("sr", sr);
        }
};

#endif // TEST_DRSERVER_H
