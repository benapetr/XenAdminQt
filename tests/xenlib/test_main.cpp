#include <QtTest>
#include "xenlib/xensearch/propertyaccessorhelper.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xencache.h"
#include "xenlib/utils/misc.h"
#include "xenlib/xen/vif.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xen/actions/host/savepoweronsettingsaction.h"
#include "xenlib/xen/actions/pool/addhosttopoolaction.h"
#include "xenlib/xen/actions/sr/detachsraction.h"
#include "xenlib/xen/actions/sr/srrepairaction.h"
#include "xenlib/xen/actions/host/installservercertificateaction.h"
#include "xenlib/xen/actions/network/destroybondaction.h"
#include "xenlib/xen/actions/pool/createpoolaction.h"
#include "xenlib/xen/actions/vif/deletevifaction.h"
#include "xenlib/xen/actions/vif/updatevifaction.h"
#include "xenlib/xen/actions/vm/vmcloneaction.h"
#include "xenlib/xen/actions/vm/resumeandstartvmsaction.h"
#include "xenlib/xen/actions/vm/vmdestroyaction.h"
#include "xenlib/xen/actions/vm/vmsnapshotdeleteaction.h"
#include "xenlib/xen/actions/vm/createcddriveaction.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/resourcereport.h"
#include "xenlib/metricupdater.h"
#include "xenlib/utils/xlsxwriter.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/role.h"
#include "xenlib/utils/vhdfile.h"
#include "xenlib/utils/importfile.h"
#include "xenlib/utils/vncdes.h"
#include "xenlib/alerts/alertmanager.h"
#include "xenlib/xen/actions/wlb/wlbrecommendations.h"
#include "xenlib/xen/xenobjecttype.h"
#include "xenlib/ovf/ovfpackage.h"
#include "xenlib/ovf/ovfwriter.h"
#include "xenlib/utils/decompressgzaction.h"
#include "xenlib/ovf/tarheader.h"
#include <QBuffer>
#include "test_helpers.h"
#include "test_ovfdata.h"
#include "test_drserver.h"
#include "test_transportserver.h"
#include "xenlib/xen/network/connectionworker.h"
#include "xenlib/xen/jsonrpcclient.h"
#include "xenlib/xen/failure.h"
#include "xenlib/xen/xenapi/xenapi_VM.h"
#include "xenlib/xen/actions/host/changehostautostartaction.h"
#include "xenlib/xen/actions/host/enablehostaction.h"
#include "xenlib/xen/actions/host/evacuatehostaction.h"
#include "xenlib/xen/actions/host/reboothostaction.h"
#include "xenlib/xen/actions/host/shutdownhostaction.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/eventpoller.h"
#include "xenlib/xen/actions/vm/createvmaction.h"
#include "xenlib/xen/actions/vm/gpuassignaction.h"
#include "xenlib/xen/actions/vm/vmstartabstractaction.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pooljoinrules.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "xenlib/xen/network/heartbeat.h"
#include "xenlib/xen/network/httpclient.h"
#include "xenlib/xen/actions/network/changenetworkingaction.h"
#include "xenlib/xen/actions/network/setsecondarymanagementpurposeaction.h"
#include "xenlib/xen/actions/pool/rotatepoolsecretaction.h"
#include "xenlib/xen/vgputype.h"
#include "xenlib/xen/actions/pool/setpoolpropertyaction.h"
#include "xenlib/xen/actions/dr/dractions.h"
#include "xenlib/xen/actions/dr/drprecheckaction.h"
#include "xenlib/xen/actions/sr/iscsipopulateactions.h"
#include "xenlib/xen/actions/sr/srcreateaction.h"
#include "xenlib/xen/actions/sr/srintroduceaction.h"
#include "xenlib/xen/actions/sr/srprobeaction.h"
#include "xenlib/xen/actions/sr/srreattachaction.h"
#include "xenlib/xen/actions/vdi/movevirtualdiskaction.h"
#include "xenlib/xen/actions/vm/importapplianceaction.h"
#include "xenlib/xen/actions/vm/importimageaction.h"
#include "xenlib/xen/actions/vm/importvmaction.h"
#include "xenlib/xen/actions/vm/exportvmaction.h"
#include "xenlib/xen/actions/vm/vmmoveaction.h"
#include "xenlib/xen/actions/vdi/creatediskaction.h"
#include "xenlib/xen/actions/vbd/vbdcreateandplugaction.h"
#include "xenlib/xen/actions/vbd/vbdeditaction.h"
#include "xenlib/xen/actions/vdi/migratevirtualdiskaction.h"
#include "xenlib/xen/actions/vm/exportapplianceaction.h"
#include "xenlib/xen/actions/vm/vmimportactionbase.h"
#include "xenlib/xen/actions/vm/vmrebootaction.h"
#include "xenlib/xen/actions/network/createbondaction.h"
#include "xenlib/xen/actions/network/createsriovaction.h"
#include "xenlib/xen/actions/vm/vmshutdownaction.h"
#include "xenlib/xensearch/group.h"
#include "xenlib/xensearch/iacceptgroups.h"
#include "xenlib/xensearch/queries.h"
#include "xenlib/xensearch/grouping.h"
#include "xenlib/xensearch/groupingtag.h"
#include "xenlib/xensearch/searchmarshalling.h"
#include "xenlib/xensearch/searchmanager.h"
#include "xenlib/customfields/customfieldsmanager.h"
#include "xenlib/xen/actions/vm/installpvtoolsaction.h"
#include "xenlib/xen/vdi.h"
#include <QSignalSpy>
#include "xenlib/xensearch/search.h"
#include "xenlib/xensearch/sort.h"
#include "xenlib/xensearch/query.h"
#include "xenlib/xensearch/queryscope.h"
#include "xenlib/xen/network/certificatemanager.h"
#include "xenlib/xen/network.h"
#include "xenlib/xen/pif.h"
#include "xenlib/xen/friendlynames.h"
#include "xenlib/xen/message.h"
#include "xenlib/alerts/messagealert.h"
#include "xenlib/alerts/failedloginattemptalert.h"
#include "xenlib/alerts/iqnalert.h"
#include "xenlib/xen/vmss.h"
#include "xenlib/xen/subject.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/actions/folders/folderaction.h"
#include "xenlib/xen/actions/general/globaltagaction.h"
#include "xenlib/xen/actions/general/perfmondefinitionaction.h"
#include "xenlib/folders/foldersmanager.h"
#include "xenlib/operations/multipleaction.h"
#include "xenlib/operations/multipleactionlauncher.h"
#include "xenlib/operations/operationmanager.h"
#include "xenlib/operations/parallelaction.h"
#include "xenlib/alerts/leafcoalescealert.h"
#include "xenlib/utils/downloadfileaction.h"
#include "xenlib/utils/filelogger.h"
#include "xenlib/xen/actions/host/restarttoolstackaction.h"
#include "xenlib/xen/hiddenobjects.h"
#include "xenlib/xen/vmappliance.h"
#include "xenlib/vmhelpers.h"
#include "xenlib/xen/pusb.h"
#include "xenlib/xen/actions/nrpe/nrpehostconfiguration.h"
#include "xenlib/xen/sr.h"
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif
#include <cmath>
#include <QNetworkProxy>
#include <QTemporaryFile>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTextStream>
#include <atomic>
#include <memory>

// ─────────────────────────────────────────────────────────────────────────────
// Helpers: build minimal cache entries to exercise VM methods in isolation
// ─────────────────────────────────────────────────────────────────────────────

static QSharedPointer<VM> makeVm(const QString& ref, const QVariantMap& data)
{
    XenCache* cache = XenCache::GetDummy();
    cache->Update(XenObjectType::VM, ref, data);
    return QSharedPointer<VM>(new VM(nullptr, ref));
}

static QVariantMap normalVm(const QString& powerState = "Halted",
                             const QVariantList& allowedOps = QVariantList{"export"})
{
    QVariantMap d;
    d["power_state"]         = powerState;
    d["is_a_template"]       = false;
    d["is_control_domain"]   = false;
    d["allowed_operations"]  = allowedOps;
    d["name_label"]          = "Test VM";
    return d;
}

class HaTestStartAction : public VMStartAbstractAction
{
public:
    HaTestStartAction(QSharedPointer<VM> vm, WarningDialogHAInvalidConfig warning, bool isStart)
        : VMStartAbstractAction(vm, "Test HA start", warning, nullptr), m_isStart(isStart) {}
    bool IsStart() const override { return this->m_isStart; }
    VMStartAbstractAction* Clone() override { return nullptr; }
    bool performed = false;
protected:
    void run() override { this->startOrResumeVmWithHa(0, 100); }
    void doAction(int, int) override { this->performed = true; }
private:
    bool m_isStart;
};

//! Runs until it is told to stop. The state is shared so that it outlives the action.
// Uploads one disk, as the imports do
class UploadTestAction : public VmImportActionBase
{
public:
    UploadTestAction(XenConnection* connection, const QString& fileName)
        : VmImportActionBase(connection, "Upload", QString()), m_fileName(fileName) {}
    QString Disk;

protected:
    void run() override { this->Disk = this->uploadDisk("OpaqueRef:sr", "disk", this->m_fileName, 0, 0, 100); }

private:
    QString m_fileName;
};

// A dynamic VHD as xapi sends it: footer, header, table, blocks, footer
QByteArray makeVhd(int blocks)
{
    const auto put = [](QByteArray& data, int offset, quint64 value, int bytes)
    {
        for (int i = 0; i < bytes; ++i)
            data[offset + i] = char(value >> (8 * (bytes - 1 - i)));
    };
    const int blockSize = 2 * 1024 * 1024;
    QByteArray footer(512, 0), header(1024, 0), table(512, char(0xff)), data;
    footer.replace(0, 8, "conectix");
    put(footer, 16, 512, 8);
    put(footer, 48, quint64(blocks + 1) * blockSize, 8);
    put(footer, 60, 3, 4);
    header.replace(0, 8, "cxsparse");
    put(header, 16, 2048, 8);
    put(header, 28, quint64(blocks + 1), 4); // the last one is not in use
    put(header, 32, blockSize, 4);
    for (int i = 0; i < blocks; ++i)
    {
        put(table, i * 4, quint64(2560 + i * (512 + blockSize)) / 512, 4);
        data += QByteArray(512, char(0xff)) + QByteArray(blockSize, char('a' + i));
    }
    return footer + header + QByteArray(512, 0) + table + data + footer;
}

class BlockingTestAction : public AsyncOperation
{
public:
    struct State
    {
        QSemaphore started;
        QSemaphore mayFinish;
        QAtomicInt finished = 0;
    };

    BlockingTestAction(XenConnection* connection, const std::shared_ptr<State>& state, QObject* parent)
        : AsyncOperation(connection, "Test action", "", true, parent), m_state(state) {}
protected:
    void run() override
    {
        const std::shared_ptr<State> state = this->m_state;
        state->started.release();
        state->mayFinish.tryAcquire(1, 10000);
        state->finished.storeRelease(1);
        this->checkCancelled();
    }
private:
    std::shared_ptr<State> m_state;
};

//! A pool admin, who may do everything, and a VM operator
static void fillRoles(XenCache* cache)
{
    const QStringList operatorCalls{"vm.start", "vm.add_to_other_config/key:folder", "vm.add_to_other_config/key:xencenter.customfields.*"};
    QVariantList operatorRefs, adminRefs;
    for (const QString& call : operatorCalls + QStringList{"sr.create", "vm.add_to_other_config"})
    {
        const QString ref = "OpaqueRef:" + call;
        cache->Update(XenObjectType::Role, ref, QVariantMap{{"name_label", call}, {"subroles", QVariantList()}});
        adminRefs.append(ref);
        if (operatorCalls.contains(call))
            operatorRefs.append(ref);
    }
    cache->Update(XenObjectType::Role, "OpaqueRef:pool-admin", QVariantMap{{"name_label", "pool-admin"}, {"subroles", adminRefs}});
    cache->Update(XenObjectType::Role, "OpaqueRef:vm-operator", QVariantMap{{"name_label", "vm-operator"}, {"subroles", operatorRefs}});
}

// A pool of two members that both are this computer: 127.0.0.1, the coordinator, and 127.1
struct FakePool
{
    enum Mode { Working, Dead, Supporter, Booting };
    std::atomic<int> mode{Working};
    std::atomic<int> logins{0};
    std::atomic<int> polls{0};
    std::atomic<bool> breakSync{false};
    std::atomic<int> quietMs{200}; // How long there are no events
    QString ref = "OpaqueRef:p";
    TransportTestServer api;

    FakePool(const QString& cert, const QString& key) : api(cert, key, QVector<TransportTestServer::Reply>(1000, TransportTestServer::Truncated))
    {
        this->api.setHandler([this](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
            {
                ++this->logins;
                if (this->mode == Dead)
                    return false;
                if (this->mode == Supporter)
                    answer = QJsonObject{{"api_error", QJsonArray{"HOST_IS_SLAVE", "127.0.0.1"}}};
                else if (this->mode == Booting)
                    answer = QJsonObject{{"api_error", QJsonArray{"HOST_STILL_BOOTING"}}};
                else
                    answer = "OpaqueRef:session";
                return true;
            }
            if (this->breakSync && method == "event.from")
                return false;
            if (method == "event.from")
            {
                const bool first = params.at(2).toString().isEmpty();
                if (!first)
                {
                    ++this->polls;
                    QThread::msleep(this->quietMs);
                }
                auto add = [](const QString& type, const QString& ref, const QJsonObject& record)
                {
                    return QJsonObject{{"class", type}, {"operation", "add"}, {"ref", ref}, {"snapshot", record}};
                };
                QJsonArray events;
                if (first)
                {
                    events.append(add("host", "OpaqueRef:h1", {{"name_label", "one"}, {"address", "127.0.0.1"}}));
                    events.append(add("host", "OpaqueRef:h2", {{"name_label", "two"}, {"address", "127.1"}}));
                    events.append(add("pool", this->ref, {{"name_label", "pool"}, {"master", "OpaqueRef:h1"},
                                                             {"ha_enabled", true}}));
                }
                answer = QJsonObject{{"events", events}, {"token", "1"}};
                return true;
            }
            if (method.endsWith("get_all_records"))
                answer = QJsonObject();
            else
                answer = QJsonValue(QJsonValue::Null);
            return true;
        });
    }
};

// The timer that waits for the next attempt, to be started without the wait
static QTimer* pendingAttempt(XenConnection& connection)
{
    for (QTimer* timer : connection.findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly))
    {
        if (timer->isActive() && timer->interval() >= 5000)
            return timer;
    }
    return nullptr;
}

class PollingTestAction : public AsyncOperation
{
    public:
        explicit PollingTestAction(XenConnection* connection) : AsyncOperation(connection, "Poll", "") {}

    protected:
        void run() override { this->pollToCompletion("OpaqueRef:task"); }
};

//! Reports the load like the servers of a pool, which differ by the name they are asked by
class LoadReportServer : public QTcpServer
{
    public:
        QMap<QString, QMap<QString, double>> reports; //!< Name -> "vm:uuid:metric" -> value
        QStringList asked;

        explicit LoadReportServer(XenConnection* connection)
        {
            this->listen(QHostAddress::Any); // "localhost" may be the IPv6 address
            connect(this, &QTcpServer::newConnection, this, [this]()
            {
                QTcpSocket* socket = this->nextPendingConnection();
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]()
                {
                    const QByteArray request = socket->readAll();
                    const QString name = request.mid(request.toLower().indexOf("host: ") + 6).split(':').value(0);
                    this->asked << name;
                    QString legend, row;
                    const QMap<QString, double> report = this->reports.value(name);
                    for (auto it = report.constBegin(); it != report.constEnd(); ++it)
                    {
                        legend += "<entry>AVERAGE:" + it.key() + "</entry>";
                        row += "<v>" + (std::isnan(it.value()) ? QString("NaN") : QString::number(it.value(), 'f', 3)) + "</v>";
                    }
                    const QByteArray xml = ("<xport><meta><legend>" + legend + "</legend></meta><data><row>" + row + "</row></data></xport>").toUtf8();
                    socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(xml.size()) + "\r\n\r\n" + xml);
                    socket->disconnectFromHost();
                });
            });
            connection->SetPort(this->serverPort());
        }

        //! Asks for the load and waits for all reports
        void update(MetricUpdater* updater, int servers)
        {
            this->asked.clear();
            QSignalSpy updated(updater, &MetricUpdater::metricsUpdated);
            updater->start();
            if (updated.isEmpty() && this->asked.isEmpty() && this->started)
                updater->prod();
            this->started = true;
            QTRY_COMPARE_WITH_TIMEOUT(updated.count(), servers, 5000);
            QTest::qWait(50); // No others
            QCOMPARE(this->asked.size(), servers);
            this->asked.sort();
        }

    private:
        bool started = false;
};

class XenLibTests : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Belongs to the thread that asks for it first. In the application that is the main window's; here it could
        // be the one that checks a server's certificate.
        Xen::ConnectionsManager::instance();
    }

    void memoryEditAvailability_data()
    {
        QTest::addColumn<QString>("state");
        QTest::addColumn<bool>("metricsPresent");
        QTest::addColumn<int>("age");
        QTest::addColumn<bool>("drivers");
        QTest::addColumn<bool>("windows");
        QTest::addColumn<bool>("editable");
        QTest::newRow("halted") << QString("Halted") << false << 0 << false << false << true;
        QTest::newRow("suspended") << QString("Suspended") << true << 300 << true << false << false;
        QTest::newRow("paused") << QString("Paused") << true << 300 << true << false << false;
        QTest::newRow("running-no-metrics") << QString("Running") << false << 0 << true << false << false;
        QTest::newRow("just-rebooted") << QString("Running") << true << 10 << false << false << false;
        QTest::newRow("running-tools-known") << QString("Running") << true << 10 << true << false << true;
        QTest::newRow("running-no-tools-after-grace") << QString("Running") << true << 300 << false << false << true;
        QTest::newRow("windows-driver-report") << QString("Running") << true << 10 << true << true << true;
        QTest::newRow("windows-awaiting-drivers") << QString("Running") << true << 10 << false << true << false;
    }

    void memoryEditAvailability()
    {
        QFETCH(QString, state);
        QFETCH(bool, metricsPresent);
        QFETCH(int, age);
        QFETCH(bool, drivers);
        QFETCH(bool, windows);
        QFETCH(bool, editable);
        XenConnection connection;
        auto* cache = connection.GetCache();
        if (metricsPresent)
            cache->Update(XenObjectType::VMMetrics, "OpaqueRef:memory-metrics",
                          QVariantMap{{"start_time", QDateTime::currentDateTimeUtc().addSecs(-age).toString(Qt::ISODate)}});
        QVariantMap guest{{"os_version", QVariantMap{{"distro", windows ? "windows" : "linux"},
                                                     {"name", windows ? "Microsoft Windows" : "Linux"}}},
                           {"PV_drivers_detected", drivers}};
        if (drivers)
            guest["PV_drivers_version"] = QVariantMap{{"major", "9"}, {"minor", "0"}};
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:memory-guest", guest);
        cache->Update(XenObjectType::VM, "OpaqueRef:memory-vm",
                      QVariantMap{{"name_label", "Memory VM"}, {"power_state", state},
                                  {"metrics", metricsPresent ? "OpaqueRef:memory-metrics" : XENOBJECT_NULL},
                                  {"guest_metrics", "OpaqueRef:memory-guest"}});
        const auto vm = cache->ResolveObject<VM>("OpaqueRef:memory-vm");
        QCOMPARE(vm->CanEditMemory(), editable);
    }


    void friendlyNamesFormat()
    {
        QCOMPARE(FriendlyNames::Format("Server '{0}' has {1} of {2}", {"h1", "1", "2"}), QString("Server 'h1' has 1 of 2"));
        // Single pass: placeholders inside arguments are not substituted again
        QCOMPARE(FriendlyNames::Format("{0} and {1}", {"{1}", "x"}), QString("{1} and x"));
        // Missing arguments leave the placeholder
        QCOMPARE(FriendlyNames::Format("{0} {1}", {"a"}), QString("a {1}"));
    }

    void messageFriendlyLookups()
    {
        QCOMPARE(Message::FriendlyName("HA_HOST_FAILED"), QString("Server failed"));
        QCOMPARE(Message::FriendlyBody("HA_HOST_FAILED"), QString("Server '{0}' has failed."));
        QCOMPARE(Message::FriendlyAction("PBD_PLUG_FAILED_ON_SERVER_START"), QString("Repair Storage"));
        QVERIFY(Message::FriendlyName("NOT_A_REAL_MESSAGE").isEmpty());
    }

    void serverAlertsHaveTheirDateAndServer()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}, {"master", "OpaqueRef:first"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:first", QVariantMap{{"name_label", "first"}, {"uuid", "first-uuid"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:second", QVariantMap{{"name_label", "second"}, {"uuid", "second-uuid"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"uuid", "vm-uuid"}});

        const QDateTime expected(QDate(2026, 2, 4), QTime(8, 31, 23), Qt::UTC);
        const auto make = [&](const QString& cls, const QString& uuid, const QString& timestamp)
        {
            return QSharedPointer<XenLib::Alert>(XenLib::MessageAlert::ParseMessage(&connection, QVariantMap{
                {"ref", "OpaqueRef:msg"}, {"name", "TEST"}, {"cls", cls}, {"obj_uuid", uuid}, {"priority", 3}, {"timestamp", timestamp}}));
        };
        const auto ofHost = make("Host", "second-uuid", "20260204T08:31:23Z");
        QCOMPARE(ofHost->GetTimestamp(), expected);
        QCOMPARE(ofHost->GetTimestamp().timeSpec(), Qt::LocalTime);
        QCOMPARE(ofHost->GetHostUuid(), QString("second-uuid"));
        const auto ofVm = make("VM", "vm-uuid", "2026-02-04T08:31:23Z");
        QCOMPARE(ofVm->GetTimestamp(), expected);
        QCOMPARE(ofVm->GetHostUuid(), QString("first-uuid")); // the coordinator, as in C#

        cache->Update(XenObjectType::Message, "OpaqueRef:msg", QVariantMap{{"timestamp", "20260204T08:31:23Z"}});
        QCOMPARE(cache->ResolveObject<Message>("OpaqueRef:msg")->Timestamp(), expected);
    }

    void storageThroughputAlarmsAreInMebibytes()
    {
        XenConnection connection;
        const QScopedPointer<XenLib::Alert> alert(XenLib::MessageAlert::ParseMessage(&connection, QVariantMap{
            {"ref", "OpaqueRef:msg"}, {"name", "ALARM"}, {"cls", "Host"}, {"obj_uuid", "host"}, {"priority", 3}, {"timestamp", "20260204T08:31:23Z"},
            {"body", "value: 50\nconfig:\n<variable><name value=\"sr_io_throughput_total_abc\"/><alarm_trigger_level value=\"0.5\"/><alarm_trigger_period value=\"60\"/></variable>"}}));
        QVERIFY2(alert->GetDescription().contains("50.0 MB/s"), qPrintable(alert->GetDescription()));
        QVERIFY2(alert->GetDescription().contains("512.0 KB/s"), qPrintable(alert->GetDescription()));
    }

    void serverAddressesMayHaveAPort_data()
    {
        QTest::addColumn<QString>("hostname");
        QTest::addColumn<int>("port");
        QTest::newRow("server") << "server" << 443;
        QTest::newRow("server:8443") << "server" << 8443;
        QTest::newRow(" 10.0.0.1:80 ") << "10.0.0.1" << 80;
        QTest::newRow("fe80::1") << "fe80::1" << 443;
        QTest::newRow("2001:db8::1:8443") << "2001:db8::1:8443" << 443;
        QTest::newRow("[fe80::1]") << "fe80::1" << 443;
        QTest::newRow("[fe80::1]:8443") << "fe80::1" << 8443;
        QTest::newRow("server:") << "server" << 443;
        QTest::newRow("server:99999") << "server" << 443;
    }

    void serverAddressesMayHaveAPort()
    {
        QString hostname;
        int port = 443;
        Misc::ParseHostnamePort(QTest::currentDataTag(), hostname, port);
        QTEST(hostname, "hostname");
        QTEST(port, "port");
    }

    void foldersAreShownWithTheirContents()
    {
        class Collector : public IAcceptGroups
        {
            public:
                QStringList Names; //!< Indented; those of groups have a colon

                IAcceptGroups* Add(Grouping* grouping, const QVariant& group, const QString& type, const QVariantMap& data, int indent, XenConnection*) override
                {
                    const QString name = data.value("name_label").toString();
                    this->Names.append(QString(indent, '.') + (grouping ? (type == "folder" ? name : grouping->getGroupName(group) + "?") + ":" : name));
                    return this;
                }

                void FinishedInThisGroup(bool) override {}
        };

        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 15000);
        QVERIFY(connection.IsConnected());
        XenCache* cache = connection.GetCache();
        const auto vm = [&](const QString& name, const QString& folder)
        {
            cache->Update(XenObjectType::VM, "OpaqueRef:" + name, QVariantMap{{"name_label", name}, {"uuid", name}, {"other_config", QVariantMap{{"folder", folder}}}});
        };
        vm("deep", "/a/b/c");
        vm("in b", "/a/b");
        vm("in a", "/a");
        vm("other", "/z");
        FoldersManager::instance()->SetCachedEmptyFolders(&connection, {"/a/empty", "/b"});

        const auto shown = [&](Search* search)
        {
            Collector found;
            search->PopulateAdapters(&connection, {&found});
            delete search;
            return found.Names;
        };
        const auto everything = []() { return new Query(new QueryScope(XenSearch::ObjectTypes::AllIncFolders), new NullPropertyQuery(XenSearch::PropertyNames::folder, false)); };
        QStringList all = shown(new Search(everything(), nullptr, "", "", false));
        all.sort();
        QCOMPARE(all, QStringList({"a", "b", "b", "c", "deep", "empty", "in a", "in b", "other", "z"}));
        // Folders in folders, first the folders and then the other objects
        QCOMPARE(shown(new Search(everything(), new FolderGrouping(nullptr), "", "", false)),
                 QStringList({"a:", ".b:", "..c:", "...deep", "..in b", ".empty:", ".in a", "b:", "z:", ".other"}));
        // Only what is in the folder. The path above the results shows where it is.
        QStringList inFolder = shown(Search::SearchFor({"/a"}, {"folder"}, &connection));
        inFolder.sort();
        QCOMPARE(inFolder, QStringList({"b", "empty", "in a"}));
    }

    void linuxGuestsAreNotTakenForWindows_data()
    {
        QTest::addColumn<bool>("windows");
        for (const char* distro : {"rhel", "sles", "oracle", "rocky", "scientific", "freebsd", "almalinux", "ubuntu", "centos"})
            QTest::newRow(distro) << false;
        QTest::newRow("windows") << true;
        QTest::newRow("") << true; // Nothing reported: created as a Windows VM
    }

    void linuxGuestsAreNotTakenForWindows()
    {
        QFETCH(bool, windows);
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:guest", QVariantMap{{"os_version", QVariantMap{{"distro", QTest::currentDataTag()}}}});
        const QVariantMap record{{"HVM_boot_policy", "BIOS order"}, {"platform", QVariantMap{{"viridian", "true"}}}};
        QVariantMap running = record;
        running["guest_metrics"] = "OpaqueRef:guest";
        cache->Update(XenObjectType::VM, "OpaqueRef:running", running);
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:running")->IsWindows(), windows);
        QVariantMap halted = record;
        halted["guest_metrics"] = XENOBJECT_NULL;
        halted["last_booted_record"] = "('struct' ('uuid' 'x') ('guest_metrics' 'OpaqueRef:guest') ('platform' ''))";
        cache->Update(XenObjectType::VM, "OpaqueRef:halted", halted);
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:halted")->IsWindows(), windows);
    }

    void toolsStatus_data()
    {
        // As in C#: 0 not installed, 1 unknown, 2 out of date, 4 I/O drivers, 8 management agent
        QTest::addColumn<bool>("windows");
        QTest::addColumn<QString>("state");
        QTest::addColumn<int>("age");
        QTest::addColumn<QVariantMap>("guest");
        QTest::addColumn<int>("status");
        const QVariantMap version{{"PV_drivers_version", QVariantMap{{"major", "8"}, {"minor", "2"}}}};
        const QVariantMap drivers{{"PV_drivers_detected", true}};
        const QVariantMap agent{{"other", QVariantMap{{"feature-static-ip-setting", "1"}}}};
        QVariantMap old = version;
        old["PV_drivers_up_to_date"] = false;
        QVariantMap both = drivers;
        both["other"] = agent.value("other");
        QTest::newRow("linux") << false << "Running" << 10 << version << 12;
        QTest::newRow("linux, out of date") << false << "Running" << 300 << old << 2;
        QTest::newRow("linux, none") << false << "Running" << 300 << QVariantMap() << 0;
        QTest::newRow("linux, just started") << false << "Running" << 10 << QVariantMap() << 1;
        QTest::newRow("linux, halted") << false << "Halted" << 300 << version << 1;
        QTest::newRow("windows") << true << "Running" << 10 << both << 12;
        QTest::newRow("windows, no agent") << true << "Running" << 10 << drivers << 4;
        QTest::newRow("windows, agent only") << true << "Running" << 300 << agent << 8;
        QTest::newRow("windows, agent only yet") << true << "Running" << 10 << agent << 1;
        QTest::newRow("windows, only a version") << true << "Running" << 300 << version << 0;
        QTest::newRow("windows, suspended") << true << "Suspended" << 300 << both << 1;
    }

    void toolsStatus()
    {
        QFETCH(bool, windows);
        QFETCH(QString, state);
        QFETCH(int, age);
        QFETCH(QVariantMap, guest);
        XenConnection connection;
        connection.SetServerTimeOffsetSeconds(1000); // The clock of the server is behind
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VMMetrics, "OpaqueRef:metrics",
                      QVariantMap{{"start_time", QDateTime::currentDateTimeUtc().addSecs(-1000 - age).toString(Qt::ISODate)}});
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:guest", guest);
        cache->Update(XenObjectType::VM, "OpaqueRef:vm",
                      QVariantMap{{"power_state", state}, {"metrics", "OpaqueRef:metrics"}, {"guest_metrics", "OpaqueRef:guest"},
                                  {"HVM_boot_policy", "BIOS order"}, {"platform", QVariantMap{{"viridian", windows ? "true" : "false"}}}});
        QTEST(cache->ResolveObject<VM>("OpaqueRef:vm")->GetVirtualizationStatus(), "status");
    }

    void detachedNetworkCardsCanBeChanged_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<bool>("works");
        QTest::newRow("detached") << "DEVICE_ALREADY_DETACHED" << true;
        QTest::newRow("refused") << "DEVICE_DETACH_REJECTED" << false;
    }

    void detachedNetworkCardsCanBeChanged()
    {
        QFETCH(QString, error);
        QFETCH(bool, works);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   QVector<TransportTestServer::Reply>(40, TransportTestServer::Truncated));
        server.setHandler([error](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            answer = "";
            if (method == "session.login_with_password")
                answer = "OpaqueRef:session";
            else if (method == "VIF.get_allowed_operations")
                answer = QJsonArray{"unplug"};
            else if (method == "VIF.unplug")
                answer = QJsonObject{{"api_error", QJsonArray{error, "OpaqueRef:vif"}}};
            else if (method == "Async.VIF.create")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "OpaqueRef:new"}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "root", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 10000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("root", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto end = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"power_state", "Running"}});
        connection.GetCache()->Update(XenObjectType::VIF, "OpaqueRef:vif", QVariantMap{{"VM", "OpaqueRef:vm"}});

        const auto calls = [&server]()
        {
            int count = 0;
            for (const QJsonObject& request : server.recordedRequests())
                count += request.value("method").toString() == "VIF.destroy";
            return count;
        };
        DeleteVIFAction remove(&connection, "OpaqueRef:vif");
        remove.RunSync(&session);
        QCOMPARE(!remove.HasError(), works);
        QCOMPARE(calls(), works ? 1 : 0);
        UpdateVIFAction update(&connection, "OpaqueRef:vm", "OpaqueRef:vif", QVariantMap{{"VM", "OpaqueRef:vm"}});
        update.RunSync(&session);
        QCOMPARE(!update.HasError(), works);
        QCOMPARE(calls(), works ? 2 : 0);
    }

    void objectsOfAllPoolsAreGroupedTogether()
    {
        class Collector : public IAcceptGroups
        {
            public:
                QStringList Names; //!< Indented; those of groups have a colon

                IAcceptGroups* Add(Grouping* grouping, const QVariant& group, const QString& type, const QVariantMap& data, int indent, XenConnection*) override
                {
                    const QString name = type.isEmpty() ? grouping->getGroupName(group) : data.value("name_label").toString();
                    this->Names.append(QString(indent, '.') + name + (grouping ? ":" : ""));
                    return this;
                }

                void FinishedInThisGroup(bool) override {}
        };

        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem"), key = QFINDTESTDATA("transport-testdata/server-key.pem");
        FakePool pools[2] = {{cert, key}, {cert, key}};
        pools[1].ref = "OpaqueRef:p2"; // The same pool can't be connected twice
        XenConnection connections[2];
        auto* manager = Xen::ConnectionsManager::instance();
        const auto end = qScopeGuard([&]()
        {
            for (XenConnection& connection : connections)
            {
                manager->RemoveConnection(&connection);
                connection.EndConnect();
            }
        });
        for (int i = 0; i < 2; ++i)
        {
            const int port = pools[i].api.startListening();
            QVERIFY(port > 0);
            connections[i].SetHostname("127.0.0.1");
            connections[i].SetPort(port);
            connections[i].SetUsername("root");
            connections[i].SetPassword("test");
            QSignalSpy results(&connections[i], &XenConnection::ConnectionResult);
            connections[i].BeginConnect(false);
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 15000);
            QVERIFY(connections[i].IsConnected());
            manager->AddConnection(&connections[i]);
        }
        const auto vm = [&](int i, const QString& name, const QString& state, const QString& folder)
        {
            const QString ref = QString("OpaqueRef:%1-%2").arg(i).arg(name);
            connections[i].GetCache()->Update(XenObjectType::VM, ref, QVariantMap{{"name_label", name}, {"uuid", ref}, {"power_state", state},
                                                                                {"other_config", QVariantMap{{"folder", folder}}}});
        };
        vm(0, "a", "Running", "/x");
        vm(0, "c", "Halted", "/x/y");
        vm(1, "b", "Running", "/x");
        vm(1, "d", "Halted", "/z");
        vm(1, "e", "Running", "/x/y");
        for (XenConnection& connection : connections)
            FoldersManager::instance()->SetCachedEmptyFolders(&connection, {});

        const auto shown = [&](Grouping* grouping, const QList<Sort>& sorting = {})
        {
            Search search(new Query(new QueryScope(XenSearch::ObjectTypes::VM), nullptr), grouping, "", "", false, {}, sorting);
            Collector found;
            search.PopulateAdapters(&connections[0], {&found});
            Q_ASSERT(search.GetItems() == 5);
            return found.Names;
        };
        QCOMPARE(shown(new PropertyGrouping(XenSearch::PropertyNames::power_state, nullptr)), QStringList({"Halted:", ".c", ".d", "Running:", ".a", ".b", ".e"}));
        QCOMPARE(shown(new FolderGrouping(nullptr)), QStringList({"x:", ".y:", "..c", "..e", ".a", ".b", "z:", ".d"}));
        QCOMPARE(shown(nullptr), QStringList({"a", "b", "c", "d", "e"}));
        QCOMPARE(shown(nullptr, {Sort("name", false)}), QStringList({"e", "d", "c", "b", "a"}));
    }

    void refusedGpuIsReported_data()
    {
        QTest::addColumn<QString>("type");
        QTest::newRow("whole") << QString();
        QTest::newRow("virtual") << "OpaqueRef:type";
    }

    void refusedGpuIsReported()
    {
        QFETCH(QString, type);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            answer = "";
            if (method == "Async.VGPU.create")
                answer = "OpaqueRef:task" + params.at(3).toString();
            else if (method == "task.get_record" && params.at(1).toString() == "OpaqueRef:task1")
                answer = QJsonObject{{"status", "failure"}, {"error_info", QJsonArray{"VM_PCI_BUS_FULL", "OpaqueRef:vm"}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}});

        const auto gpu = [&type](const char* device) { return QVariantMap{{"GPU_group", "OpaqueRef:group"}, {"type", type}, {"device", device}}; };
        const auto assign = [&](const QVariantList& gpus)
        {
            GpuAssignAction action(connection.GetCache()->ResolveObject<VM>("OpaqueRef:vm"), gpus);
            action.RunSync(&session);
            return action.GetState() == AsyncOperation::Completed && !action.HasError();
        };
        QVERIFY(assign({gpu("0")}));
        QVERIFY(!assign({gpu("0"), gpu("1"), gpu("2")}));
        QStringList made;
        for (const QJsonObject& request : server.recordedRequests())
        {
            if (request.value("method").toString() == "Async.VGPU.create")
                made << request.value("params").toArray().at(3).toString();
        }
        QCOMPARE(made, QStringList({"0", "0", "1"}));
    }

    void searchForATypeCanBeSaved_data()
    {
        QTest::addColumn<QString>("group");
        QTest::addColumn<QStringList>("found");
        QTest::newRow("vms") << "vm" << QStringList{"vm"};
        QTest::newRow("snapshots") << "snapshot" << QStringList{"snapshot"};
        QTest::newRow("templates") << "template" << QStringList{"builtin", "custom"};
        QTest::newRow("servers") << "disconnected_host" << QStringList{"server"};
        QTest::newRow("storage") << "sr" << QStringList{"local", "nfs"};
        QTest::newRow("disks") << "vdi" << QStringList{"disk"};
        QTest::newRow("networks") << "network" << QStringList{"network"};
        QTest::newRow("pools") << "pool" << QStringList{"pool"};
        QTest::newRow("vapps") << "vm_appliance" << QStringList{"vapp"};
    }

    void searchForATypeCanBeSaved()
    {
        QFETCH(QString, group);
        QFETCH(QStringList, found);
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const auto add = [cache](XenObjectType type, const QString& name, QVariantMap record = QVariantMap())
        {
            record["name_label"] = name;
            record["uuid"] = name;
            cache->Update(type, "OpaqueRef:" + name, record);
        };
        add(XenObjectType::VM, "vm");
        add(XenObjectType::VM, "snapshot", {{"is_a_snapshot", true}, {"is_a_template", true}});
        add(XenObjectType::VM, "builtin", {{"is_a_template", true}, {"is_default_template", true}, {"other_config", QVariantMap{{"default_template", "true"}}}});
        add(XenObjectType::VM, "custom", {{"is_a_template", true}});
        add(XenObjectType::Host, "server");
        add(XenObjectType::SR, "local", {{"type", "lvm"}});
        add(XenObjectType::SR, "nfs", {{"type", "nfs"}, {"shared", true}});
        add(XenObjectType::VDI, "disk");
        add(XenObjectType::Network, "network");
        add(XenObjectType::Pool, "pool");
        add(XenObjectType::VMAppliance, "vapp");

        TypeGrouping grouping;
        std::unique_ptr<Search> search(Search::SearchForNonVappGroup(&grouping, QVariant(), group));
        std::unique_ptr<Search> loaded(SearchMarshalling::LoadSearch(SearchMarshalling::SearchToXml(search.get())));
        QVERIFY(loaded);
        for (Search* each : {search.get(), loaded.get()})
        {
            QStringList names;
            for (XenObjectType type : {XenObjectType::VM, XenObjectType::Host, XenObjectType::SR, XenObjectType::VDI, XenObjectType::Network,
                                       XenObjectType::Pool, XenObjectType::VMAppliance})
            {
                for (const QVariantMap& record : cache->GetAllData(type))
                {
                    if (each->GetQuery()->getQueryFilter()->Match(record, XenObject::TypeToString(type).toLower(), &connection).toBool())
                        names << record.value("name_label").toString();
                }
            }
            names.sort();
            QCOMPARE(names, found);
        }
    }

    void scheduleAlertsNameTheSchedule()
    {
        XenConnection connection;
        connection.GetCache()->Update(XenObjectType::VMSS, "OpaqueRef:s", {{"uuid", "s"}, {"name_label", "nightly"}});
        const auto title = [&connection](const QString& name, const QString& uuid, int priority)
        {
            std::unique_ptr<XenLib::Alert> alert(XenLib::MessageAlert::ParseMessage(&connection, QVariantMap{
                {"ref", "OpaqueRef:m"}, {"name", name}, {"cls", "VMSS"}, {"obj_uuid", uuid}, {"priority", priority}}));
            return alert->GetTitle();
        };
        QVERIFY(title("VMSS_SNAPSHOT_SUCCEEDED", "s", 5).contains("'nightly'"));
        QVERIFY(title("VMSS_SNAPSHOT_MISSED_EVENT", "s", 5).contains("'nightly'"));
        QVERIFY(title("VMSS_SNAPSHOT_FAILED", "s", 3).contains("nightly"));
        QVERIFY(!title("VMSS_XAPI_LOGON_FAILURE", "s", 3).contains("VMSS"));
        QVERIFY(title("VMSS_SNAPSHOT_SUCCEEDED", "deleted", 5).contains("'Snapshot Schedule'"));
    }

    void attachedStorageThatKeepsItsNameIsReported()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");

        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        std::atomic<bool> refuse{false};
        api.setHandler([&refuse](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            answer = "";
            if (method == "host.get_all")
                answer = QJsonArray{"OpaqueRef:h"};
            else if (method.startsWith("Async."))
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "OpaqueRef:pbd"}, {"error_info", QJsonArray()}};
            else if (method == "SR.set_name_label" && refuse)
                answer = QJsonObject{{"api_error", QJsonArray{"INTERNAL_ERROR", "no"}}};
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::SR, "OpaqueRef:sr", {{"uuid", "sr"}, {"name_label", "old"}});

        for (const bool refused : {false, true})
        {
            refuse = refused;
            SrReattachAction action(connection.GetCache()->ResolveObject<SR>("OpaqueRef:sr"), "new", "", {});
            action.RunAsync();
            QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
            QThreadPool::globalInstance()->waitForDone(5000);
            QCOMPARE(action.HasError(), refused);
        }
    }

    void alertsGoWithTheirConnection()
    {
        XenLib::AlertManager* manager = XenLib::AlertManager::instance();
        const auto clear = qScopeGuard([manager]() { manager->ClearAllAlerts(); });
        std::unique_ptr<XenConnection> first(new XenConnection), second(new XenConnection);
        for (XenConnection* connection : {first.get(), second.get()})
        {
            const QString name = connection == first.get() ? "first" : "second";
            connection->GetCache()->Update(XenObjectType::Host, "OpaqueRef:" + name, QVariantMap{{"name_label", name},
                {"uuid", name}, {"other_config", QVariantMap{{"iscsi_iqn", "iqn.same"}}}});
            manager->AddAlert(XenLib::MessageAlert::ParseMessage(connection, QVariantMap{
                {"ref", "OpaqueRef:" + name}, {"name", "TEST"}, {"cls", "Host"}, {"obj_uuid", name}, {"priority", 3}}));
        }
        XenLib::IqnAlert::PerformCheck({first.get(), second.get()}); // About both servers
        QCOMPARE(manager->AlertCount(), 3);

        manager->RemoveAlerts(first.get());
        QCOMPARE(manager->AlertCount(), 1);
        QCOMPARE(manager->GetAllAlerts().first()->GetConnection(), second.get());

        // One that is still there when its connection goes, for whatever reason, says so
        second.reset();
        XenLib::Alert* alert = manager->GetAllAlerts().first();
        QVERIFY(!alert->GetConnection());
        alert->GetTitle();
        alert->AppliesTo();
        QVERIFY(alert->IsAllowedToDismiss());
    }

    void existingMessagesBecomeAlerts()
    {
        XenLib::AlertManager* manager = XenLib::AlertManager::instance();
        const auto clear = qScopeGuard([manager]() { manager->ClearAllAlerts(); });
        XenConnection connection, other;
        XenCache* cache = connection.GetCache();
        for (const QString& name : {"PBD_PLUG_FAILED_ON_SERVER_START", "VM_STARTED", "HA_POOL_OVERCOMMITTED", "ALARM"})
        {
            cache->Update(XenObjectType::Message, "OpaqueRef:" + name, QVariantMap{{"ref", "OpaqueRef:" + name}, {"name", name},
                {"cls", "Host"}, {"obj_uuid", "u"}, {"priority", 3}, {"timestamp", "20260204T08:31:23Z"}});
        }
        QSignalSpy changes(manager, &XenLib::AlertManager::collectionChanged);
        XenLib::MessageAlert::AddMessages(&connection, cache->GetAllData(XenObjectType::Message));
        QCOMPARE(manager->AlertCount(), 2);
        QCOMPARE(changes.count(), 1); // The page is rebuilt once, not for each message

        // Changes of a message, and one that arrives in both ways, don't show it twice
        XenLib::MessageAlert::AddMessages(&connection, cache->GetAllData(XenObjectType::Message));
        QCOMPARE(manager->AlertCount(), 2);
        XenLib::MessageAlert::AddMessages(&other, {QVariantMap{{"ref", "OpaqueRef:ALARM"}, {"name", "ALARM"}}});
        QCOMPARE(manager->AlertCount(), 3);
    }

    void objectOutlivesItsConnection()
    {
        std::unique_ptr<XenConnection> connection(new XenConnection);
        connection->GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}});
        const QSharedPointer<VM> vm = connection->GetCache()->ResolveObject<VM>("OpaqueRef:vm");
        QCOMPARE(vm->GetName(), QString("vm"));
        connection.reset(); // The server is removed while a window still shows its VM
        QVERIFY(!vm->GetConnection());
        QCOMPARE(vm->GetCache(), XenCache::GetDummy());
        QVERIFY(!vm->IsValid());
        QCOMPARE(vm->GetName(), QString());
    }

    void failedLoginAttemptAlert()
    {
        XenConnection connection;
        connection.GetCache()->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"uuid", "pool-uuid"}, {"name_label", "MyPool"}});

        auto make = [&](const QString& body)
        {
            return QSharedPointer<XenLib::Alert>(XenLib::MessageAlert::ParseMessage(&connection, QVariantMap{
                {"ref", "OpaqueRef:msg"}, {"name", "FAILED_LOGIN_ATTEMPTS"}, {"cls", "Pool"},
                {"obj_uuid", "pool-uuid"}, {"body", body}, {"priority", 3}, {"timestamp", 0}}));
        };

        auto full = make("<body><total>12</total><unknown>2</unknown>"
                         "<known><number>10</number><date>20260101T10:00:00Z</date><ip>203.0.113.5</ip>"
                         "<username>root</username></known></body>");
        QVERIFY(dynamic_cast<XenLib::FailedLoginAttemptAlert*>(full.data()));
        QCOMPARE(full->GetTitle(), QString("There has been a number of failed attempts to login to 'MyPool' within the past hour."));
        const QStringList lines = full->GetDescription().split('\n');
        QCOMPARE(lines.size(), 4);
        QCOMPARE(lines.at(0), QString("There has been a total of 12 failed login attempts."));
        QCOMPARE(lines.at(1), QString("2 attempts originated from unknown sources."));
        QCOMPARE(lines.at(2), QString("The most common attempts originated from the following sources:"));
        QVERIFY(lines.at(3).startsWith("- IP address: 203.0.113.5, Number of attempts: 10, Last attempt on: "));
        QVERIFY(lines.at(3).endsWith(", Username: root"));

        auto allUnknown = make("<body><unknown>5</unknown></body>");
        QCOMPARE(allUnknown->GetDescription(), QString("All 5 attempts originated from unknown sources."));

        // Unparsable body: description falls back to the generic MessageAlert title (C# base.Title);
        // FriendlyNames has no entry for this type, so that is the raw message name
        auto broken = make("not xml");
        QCOMPARE(broken->GetDescription(), QString("FAILED_LOGIN_ATTEMPTS"));
    }

    void fileLoggerBatchesFiltersAndRotates()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FileLogger logger;
        const QMessageLogContext context;
        auto readLog = [](const QString& path)
        {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };

        logger.Configure(true, false, FileLogger::MinimumTotalBytes, dir.path(), "Test");
        const QString logPath = logger.GetLogFilePath();
        QCOMPARE(logPath, QDir(dir.path()).filePath("Test.log"));

        // Debug is dropped unless verbose; other messages wait in memory until a flush
        logger.Write(QtDebugMsg, context, "debug line");
        logger.Write(QtInfoMsg, context, "info line");
        logger.Write(QtWarningMsg, context, "CONNECT Cookie: session_id=OpaqueRef:secret-session");
        QVERIFY(!QFileInfo::exists(logPath));
        logger.Flush();
        QString text = readLog(logPath);
        QVERIFY(text.contains("INFO  [") && text.contains("] - info line"));
        QVERIFY(!text.contains("debug line"));
        QVERIFY(text.contains("session_id=<hidden>"));
        QVERIFY(!text.contains("secret-session"));

        // Errors are written straight away
        logger.Write(QtCriticalMsg, context, "error line");
        QVERIFY(readLog(logPath).contains("ERROR [") );

        logger.Configure(true, true, FileLogger::MinimumTotalBytes, dir.path(), "Test");
        logger.Write(QtDebugMsg, context, "verbose debug line");
        logger.Flush();
        QVERIFY(readLog(logPath).contains("DEBUG [") );

        // Turned off: nothing more reaches the disk
        const qint64 sizeBefore = QFileInfo(logPath).size();
        logger.Configure(false, true, FileLogger::MinimumTotalBytes, dir.path(), "Test");
        logger.Write(QtCriticalMsg, context, "not written");
        logger.Flush();
        QCOMPARE(QFileInfo(logPath).size(), sizeBefore);

        // Writing three times the cap keeps FileCount files, each within its share of the cap
        logger.Configure(true, false, FileLogger::MinimumTotalBytes, dir.path(), "Test");
        const QString filler(1000, QLatin1Char('x'));
        for (int i = 0; i < 3 * 1024; ++i)
            logger.Write(QtWarningMsg, context, filler);
        logger.Flush();
        qint64 total = 0;
        for (const QString& path : logger.GetLogFilePaths())
        {
            QVERIFY2(QFileInfo::exists(path), qPrintable(path));
            QVERIFY(QFileInfo(path).size() <= logger.GetMaxFileBytes());
            total += QFileInfo(path).size();
        }
        QVERIFY(total <= FileLogger::MinimumTotalBytes);
        QVERIFY(!QFileInfo::exists(logPath + "." + QString::number(FileLogger::FileCount)));
    }

    void serverCertificateTrustOnFirstUse()
    {
        QFile pem(QFINDTESTDATA("transport-testdata/server-cert.pem"));
        QVERIFY(pem.open(QIODevice::ReadOnly));
        const QSslCertificate cert(pem.readAll());
        QVERIFY(!cert.isNull());

        XenCertificateManager* manager = XenCertificateManager::instance();
        const QString host = "tofu-test.invalid";
        using Prompt = XenCertificateManager::CertificatePrompt;
        const QList<QSslError> selfSigned{QSslError(QSslError::SelfSignedCertificate, cert)};

        // Only a host name mismatch still counts as a trusted chain (shown in the prompt)
        QVERIFY(!XenCertificateManager::IsTrustedChain(selfSigned));
        QVERIFY(XenCertificateManager::IsTrustedChain({QSslError(QSslError::HostNameMismatch, cert)}));

        // Restore the singleton for the other tests (no handler = accept everything)
        const auto restore = qScopeGuard([manager]() {
            manager->SetPromptHandler(nullptr);
            manager->SetKnownServers({});
            manager->SetWarnUnrecognizedCertificate(true);
            manager->SetWarnChangedCertificate(true);
        });
        manager->SetKnownServers({});

        // No handler (C#: no MainWindow): accepted without being remembered
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QVERIFY(manager->GetKnownServers().isEmpty());

        QList<Prompt> prompts;
        XenCertificateManager::PromptResult answer;
        manager->SetPromptHandler([&](Prompt prompt, const QSslCertificate&, const QString&, bool trusted) {
            prompts.append(prompt);
            Q_UNUSED(trusted)
            return answer;
        });

        // Unknown certificate, rejected: not remembered
        answer = {false, false};
        QVERIFY(!manager->ValidateServerCertificate(cert, selfSigned, host));
        QCOMPARE(prompts, QList<Prompt>{Prompt::Unknown});
        QVERIFY(!manager->GetKnownServers().contains(host));

        // Accepted: remembered by SHA-1, and not asked again
        answer = {true, false};
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QCOMPARE(manager->GetKnownServers().value(host), XenCertificateManager::CertificateHashString(cert));
        QCOMPARE(manager->GetKnownServers().value(host).length(), 40);
        prompts.clear();
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QVERIFY(prompts.isEmpty());

        // Different remembered hash: "changed" prompt; rejecting keeps the old hash
        manager->SetKnownServers({{host, "OLDHASH"}});
        answer = {false, false};
        QVERIFY(!manager->ValidateServerCertificate(cert, selfSigned, host));
        QCOMPARE(prompts, QList<Prompt>{Prompt::Changed});
        QCOMPARE(manager->GetKnownServers().value(host), QString("OLDHASH"));

        // Accepting with "Always ignore" replaces the hash and turns off change warnings
        answer = {true, true};
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QCOMPARE(manager->GetKnownServers().value(host), XenCertificateManager::CertificateHashString(cert));
        QVERIFY(!manager->GetWarnChangedCertificate());

        // Change warnings off: a changed certificate is replaced silently
        prompts.clear();
        manager->SetKnownServers({{host, "OLDHASH"}});
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QVERIFY(prompts.isEmpty());

        // New-certificate warnings off: an unknown one is added silently
        manager->SetKnownServers({});
        manager->SetWarnUnrecognizedCertificate(false);
        QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, host));
        QVERIFY(prompts.isEmpty());
        QVERIFY(manager->GetKnownServers().contains(host));

        // No SSL errors (C# SslPolicyErrors.None): accepted without any check
        manager->SetKnownServers({});
        manager->SetWarnUnrecognizedCertificate(true);
        QVERIFY(manager->ValidateServerCertificate(cert, {}, host));
        QVERIFY(manager->GetKnownServers().isEmpty());

        // A certificate a known pool reports for one of its hosts (e.g. the member a console
        // connects to) is accepted without a prompt and remembered for that host name
        {
            XenConnection* pool = new XenConnection();
            Xen::ConnectionsManager::instance()->AddConnection(pool);
            const auto removePool = qScopeGuard([pool]() { Xen::ConnectionsManager::instance()->RemoveConnection(pool); });
            QString sha256 = QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex()).toUpper();
            for (int i = sha256.length() - 2; i > 0; i -= 2)
                sha256.insert(i, ':'); // XAPI format AA:BB:...
            pool->GetCache()->Update(XenObjectType::Certificate, "OpaqueRef:cert",
                                     QVariantMap{{"type", "host"}, {"fingerprint_sha256", sha256}});
            QVERIFY(XenCertificateManager::IsKnownPoolCertificate(cert));

            manager->SetKnownServers({});
            manager->SetWarnUnrecognizedCertificate(true);
            prompts.clear();
            QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, "member-by-ip.invalid"));
            QVERIFY(prompts.isEmpty());
            QCOMPARE(manager->GetKnownServers().value("member-by-ip.invalid"), XenCertificateManager::CertificateHashString(cert));
        }
        QVERIFY(!XenCertificateManager::IsKnownPoolCertificate(cert));

        // XAPI before 1.295: a member without a certificate record is accepted by its
        // address, without a prompt and without being remembered
        {
            XenConnection* pool = new XenConnection();
            Xen::ConnectionsManager::instance()->AddConnection(pool);
            const auto removePool = qScopeGuard([pool]() { Xen::ConnectionsManager::instance()->RemoveConnection(pool); });
            pool->GetCache()->Update(XenObjectType::Host, "OpaqueRef:member", QVariantMap{{"address", "10.0.0.2"}});

            manager->SetKnownServers({});
            prompts.clear();
            QVERIFY(manager->ValidateServerCertificate(cert, selfSigned, "10.0.0.2"));
            QVERIFY(prompts.isEmpty());
            QVERIFY(manager->GetKnownServers().isEmpty());

            // Once the pool records a certificate for that host, a different one is not trusted
            pool->GetCache()->Update(XenObjectType::Certificate, "OpaqueRef:other",
                                     QVariantMap{{"type", "host"}, {"host", "OpaqueRef:member"}, {"fingerprint_sha256", "AA:BB"}});
            QVERIFY(!XenCertificateManager::IsUnrecordedPoolMember("10.0.0.2"));
            QVERIFY(!XenCertificateManager::IsUnrecordedPoolMember("10.0.0.3"));
        }

        // A missing certificate with errors is rejected
        QVERIFY(!manager->ValidateServerCertificate(QSslCertificate(), selfSigned, host));
    }

    void hiddenObjectsKeepObjectsOutOfTheTree()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:new-vm", QVariantMap{{"name_label", "new"}, {"power_state", "Halted"}});
        QSharedPointer<XenObject> vm = cache->ResolveObject(XenObjectType::VM, "OpaqueRef:new-vm");

        QSignalSpy changed(HiddenObjects::instance(), &HiddenObjects::Changed);
        QVERIFY(!HiddenObjects::IsHidden("OpaqueRef:new-vm"));
        QVERIFY(!XenSearch::Group::Hide(vm, false));

        HiddenObjects::Hide("OpaqueRef:new-vm");
        QVERIFY(HiddenObjects::IsHidden("OpaqueRef:new-vm"));
        // Hidden by a running operation even when the user shows hidden objects
        QVERIFY(XenSearch::Group::Hide(vm, true));

        HiddenObjects::Show("OpaqueRef:new-vm");
        QVERIFY(!HiddenObjects::IsHidden("OpaqueRef:new-vm"));
        QVERIFY(!XenSearch::Group::Hide(vm, false));
        QCOMPARE(changed.count(), 2);
    }

    void defaultVmNameSkipsTakenAndHiddenNames()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        QCOMPARE(VMHelpers::MakeHiddenName("Debian"), QString("__gui__Debian"));

        // C# Helpers.DefaultVMName always numbers, starting at 1
        QCOMPARE(VMHelpers::DefaultVMName("Debian", &connection), QString("Debian (1)"));

        cache->Update(XenObjectType::VM, "OpaqueRef:a", QVariantMap{{"name_label", "Debian (1)"}});
        // A VM still being created under the next name holds it too
        cache->Update(XenObjectType::VM, "OpaqueRef:b", QVariantMap{{"name_label", "__gui__Debian (2)"}});
        QCOMPARE(VMHelpers::DefaultVMName("Debian", &connection), QString("Debian (3)"));
    }

    void generalTabModelHelpersMatchCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();

        // Unknown coordinator: C# version helpers answer true
        QVERIFY(Host::XapiEqualOrGreater(&connection, "23.11.0"));
        QVERIFY(Host::NaplesOrGreater(&connection));

        cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{
            {"uuid", "host-uuid"},
            {"software_version", QVariantMap{{"xapi", "22.27.0"}, {"platform_version", "2.9.0"}}},
            {"other_config", QVariantMap{{"multipathed", "true"}, {"mpath-boot", "[1, 2]"}}}});
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"master", "OpaqueRef:h"}});
        QVERIFY(Host::XapiEqualOrGreater(&connection, "22.26.0"));
        QVERIFY(!Host::XapiEqualOrGreater(&connection, "23.11.0"));
        QVERIFY(!Host::NaplesOrGreater(&connection));

        QSharedPointer<Host> host = cache->ResolveObject<Host>("OpaqueRef:h");
        int current = -1, max = -1;
        QVERIFY(host->GetBootPathCounts(current, max));
        QCOMPARE(current, 1);
        QCOMPARE(max, 2);
        cache->Update(XenObjectType::Host, "OpaqueRef:h2", QVariantMap{{"other_config", QVariantMap{{"mpath-boot", "[2, 2]"}}}});
        QVERIFY(!cache->ResolveObject<Host>("OpaqueRef:h2")->GetBootPathCounts(current, max)); // not multipathed

        // Boot mode
        cache->Update(XenObjectType::VM, "OpaqueRef:uefi", QVariantMap{
            {"HVM_boot_params", QVariantMap{{"firmware", " UEFI "}}}, {"platform", QVariantMap{{"secureboot", "Auto"}}}});
        QSharedPointer<VM> uefi = cache->ResolveObject<VM>("OpaqueRef:uefi");
        QVERIFY(uefi->IsDefaultBootModeUefi());
        QCOMPARE(uefi->GetSecureBootMode(), QString("auto"));

        // Read caching: per resident host in the VDI's sm_config; the last reason in C# order wins
        cache->Update(XenObjectType::VDI, "OpaqueRef:cached", QVariantMap{{"name_label", "cached"},
            {"sm_config", QVariantMap{{"read-caching-enabled-on-host-uuid", "true"}}}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:srtype", QVariantMap{
            {"sm_config", QVariantMap{{"read-caching-reason-host-uuid", "SR_NOT_SUPPORTED"}}}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:noro", QVariantMap{
            {"sm_config", QVariantMap{{"read-caching-reason-host-uuid", "NO_RO_IMAGE"}}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:b1", QVariantMap{{"VDI", "OpaqueRef:cached"}, {"currently_attached", true}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:b2", QVariantMap{{"VDI", "OpaqueRef:srtype"}, {"currently_attached", true}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:b3", QVariantMap{{"VDI", "OpaqueRef:noro"}, {"currently_attached", true}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:b4", QVariantMap{{"VDI", "OpaqueRef:cached"}, {"currently_attached", false}});

        cache->Update(XenObjectType::VM, "OpaqueRef:rc", QVariantMap{
            {"resident_on", "OpaqueRef:h"}, {"VBDs", QVariantList{"OpaqueRef:b1", "OpaqueRef:b4"}}});
        QSharedPointer<VM> cachingVm = cache->ResolveObject<VM>("OpaqueRef:rc");
        QVERIFY(cachingVm->ReadCachingEnabled());
        QCOMPARE(cachingVm->ReadCachingVDIs().size(), 1);

        cache->Update(XenObjectType::VM, "OpaqueRef:norc", QVariantMap{
            {"resident_on", "OpaqueRef:h"}, {"VBDs", QVariantList{"OpaqueRef:b2", "OpaqueRef:b3", "OpaqueRef:b4"}}});
        QSharedPointer<VM> plainVm = cache->ResolveObject<VM>("OpaqueRef:norc");
        QVERIFY(!plainVm->ReadCachingEnabled());
        QCOMPARE(plainVm->ReadCachingDisabledReason(),
                 QString("This VM does not have any read-only disks or disks with a read-only parent"));
    }

    void roleListsComeFromSubroles()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Role, "OpaqueRef:p-destroy", QVariantMap{{"name_label", "message.destroy"}, {"subroles", QVariantList()}});
        cache->Update(XenObjectType::Role, "OpaqueRef:p-console", QVariantMap{{"name_label", "http/connect_console"}, {"subroles", QVariantList()}});
        cache->Update(XenObjectType::Role, "OpaqueRef:admin", QVariantMap{{"name_label", "pool-admin"},
                                                                         {"subroles", QVariantList{"OpaqueRef:p-destroy", "OpaqueRef:p-console"}}});
        cache->Update(XenObjectType::Role, "OpaqueRef:ro", QVariantMap{{"name_label", "read-only"},
                                                                      {"subroles", QVariantList{"OpaqueRef:p-console"}}});

        // C# Role.ValidRoleList, case-insensitive like the permission names
        QList<QSharedPointer<Role>> roles = Role::ValidRoles(&connection, "Message.destroy");
        QCOMPARE(roles.size(), 1);
        QCOMPARE(roles.first()->OpaqueRef(), QString("OpaqueRef:admin"));
        QCOMPARE(roles.first()->FriendlyName(), QString("Pool Admin"));
        QCOMPARE(Role::ValidRoles(&connection, "http/connect_console").size(), 2);
        QVERIFY(Role::ValidRoles(&connection, "vm.destroy").isEmpty());

        // Without a session (e.g. disconnected) nothing is refused
        QVERIFY(Role::SessionCanPerform(&connection, "Message.destroy"));
    }

    void rolesAreFoundForSeveralCalls()
    {
        XenConnection connection;
        fillRoles(connection.GetCache());
        const auto names = [&connection](const QStringList& methods)
        {
            QStringList names;
            for (const QSharedPointer<Role>& role : Role::ValidRoles(&connection, methods))
                names.append(role->GetName());
            names.sort();
            return names;
        };

        // Only a role that may do everything will do
        QCOMPARE(names({"VM.start"}), QStringList({"pool-admin", "vm-operator"}));
        QCOMPARE(names({"VM.start", "SR.create"}), QStringList({"pool-admin"}));
        QCOMPARE(names({"SR.create", "VM.start"}), QStringList({"pool-admin"}));
        // The asynchronous variants need the same role
        QCOMPARE(names({"Async.VM.start"}), QStringList({"pool-admin", "vm-operator"}));
        QCOMPARE(names({"VM.async_start"}), QStringList({"pool-admin", "vm-operator"}));
        // Calls that no role knows are ignored; the server decides
        QCOMPARE(names({"VM.start", "VM.unheard_of"}), QStringList({"pool-admin", "vm-operator"}));
        QCOMPARE(names({"VM.unheard_of"}), QStringList());

        // Some keys of a map have a permission of their own, others need the one of the call
        const QString call = "VM.add_to_other_config";
        QCOMPARE(names({call}), QStringList({"pool-admin"}));
        QCOMPARE(names({Role::MethodWithKey(call, "folder")}), QStringList({"pool-admin", "vm-operator"}));
        QCOMPARE(names({Role::MethodWithKey(call, "XenCenter.CustomFields.owner")}), QStringList({"pool-admin", "vm-operator"}));
        QCOMPARE(names({Role::MethodWithKey(call, "folders")}), QStringList({"pool-admin"}));
    }

    void objectUpdatesAreToldInBatches()
    {
        XenConnection connection;
        FoldersManager* folders = FoldersManager::instance();
        folders->RegisterEventHandlers();
        Xen::ConnectionsManager::instance()->AddConnection(&connection);
        const auto cleanUp = qScopeGuard([&]()
        {
            Xen::ConnectionsManager::instance()->RemoveConnection(&connection);
            folders->DeregisterEventHandlers();
        });
        QTest::qWait(200);

        QSignalSpy updates(&connection, &XenConnection::XenObjectsUpdated);
        QSignalSpy rebuilds(folders, &FoldersManager::FoldersChanged);
        for (int i = 0; i < 300; ++i)
        {
            const QString name = QString::number(i);
            connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:" + name, QVariantMap{{"uuid", name}, {"name_label", name},
                {"other_config", QVariantMap{{"folder", "/batch/" + name}}}});
        }
        QTRY_VERIFY(connection.GetCache()->Contains(XenObjectType::Folder, "/batch/299"));
        QTest::qWait(300); // The new folders must not start it again
        QCOMPARE(updates.count(), 1);
        QCOMPARE(rebuilds.count(), 1);

        connection.GetCache()->Remove(XenObjectType::VM, "OpaqueRef:299");
        QTRY_VERIFY(!connection.GetCache()->Contains(XenObjectType::Folder, "/batch/299"));
        QCOMPARE(updates.count(), 2);
    }

    void foldersAndTagsAreChangedByKey()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setPermissions({"vm-operator", "vm.start"});
        server.setKeepAlive();
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        FoldersManager* folders = FoldersManager::instance();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"uuid", "pool"}, {"other_config", QVariantMap{{"other", "kept"}}}});
        const auto vm = [&](const QString& name, const QString& folder, const QStringList& tags)
        {
            cache->Update(XenObjectType::VM, "OpaqueRef:" + name, QVariantMap{{"uuid", name}, {"name_label", name}, {"is_a_template", false},
                {"other_config", QVariantMap{{"folder", folder}}}, {"tags", tags}});
        };
        vm("one", "/a/b", {"old", "x"});
        vm("two", "/a/b/c", {"old", "new"});
        vm("three", "/ab", {"x"}); // not in /a
        folders->SetCachedEmptyFolders(&connection, {"/a/b/empty"});
        QVERIFY(cache->Contains(XenObjectType::Folder, "/a/b/c"));

        // What the operation asks the server for: call, object, arguments
        int seen = server.recordedRequests().size();
        const auto run = [&](AsyncOperation* operation)
        {
            const std::unique_ptr<AsyncOperation> owner(operation);
            operation->RunAsync();
            QTest::qWaitFor([operation]() { return operation->GetState() > AsyncOperation::Running; }, 10000);
            QThreadPool::globalInstance()->waitForDone(5000);
            QCoreApplication::processEvents();
            QStringList calls;
            const QList<QJsonObject> requests = server.recordedRequests();
            for (const QJsonObject& request : requests.mid(seen))
            {
                QStringList call{request.value("method").toString()};
                for (const QJsonValue& value : request.value("params").toArray())
                    call.append(value.toString());
                call.removeAt(1); // the session
                if (!call.first().startsWith("session.") && call.first() != "pool.get_all_records")
                    calls.append(call.join(' ').remove("OpaqueRef:"));
            }
            seen = requests.size();
            if (operation->GetState() != AsyncOperation::Completed)
                calls.append("failed: " + operation->GetErrorMessage());
            return calls;
        };
        const auto folder = [&](const QString& name) { return cache->ResolveObject(XenObjectType::VM, "OpaqueRef:" + name)->GetFolderPath(); };

        // Renaming takes the objects and the empty folders along, and touches no other key
        FolderAction* rename = FolderAction::Move(&connection, {{"/a/b", "/a/z"}});
        QCOMPARE(QSet<QString>(rename->GetApiMethodsToRoleCheck().cbegin(), rename->GetApiMethodsToRoleCheck().cend()).size(), 4);
        for (const QString& method : rename->GetApiMethodsToRoleCheck())
            QVERIFY2(method.contains("/key:"), qPrintable(method));
        QStringList calls = run(rename);
        QCOMPARE(calls.size(), 6);
        QVERIFY(calls.contains("vm.add_to_other_config one folder /a/z"));
        QVERIFY(calls.contains("vm.add_to_other_config two folder /a/z/c"));
        QCOMPARE(calls.mid(4), QStringList({"pool.remove_from_other_config pool EMPTY_FOLDERS", "pool.add_to_other_config pool EMPTY_FOLDERS /a/z/empty"}));
        QCOMPARE(folder("one"), QString("/a/z"));
        QCOMPARE(folder("three"), QString("/ab"));
        QVERIFY(!cache->Contains(XenObjectType::Folder, "/a/b"));
        QVERIFY(cache->Contains(XenObjectType::Folder, "/a/z/empty"));
        QCOMPARE(cache->GetPoolOfOne()->GetOtherConfig().value("other").toString(), QString("kept"));

        // Several folders at once; the one they leave stays, although nothing is in it any more
        calls = run(FolderAction::Move(&connection, {{"/a/z/c", "/c"}, {"/a/z/empty", "/empty"}, {"/nowhere", "/n"}}));
        QCOMPARE(calls, QStringList({"vm.remove_from_other_config two folder", "vm.add_to_other_config two folder /c",
                                     "pool.remove_from_other_config pool EMPTY_FOLDERS", "pool.add_to_other_config pool EMPTY_FOLDERS /empty"}));
        calls = run(FolderAction::Move(&connection, {{"/a/z", "/c/z"}}));
        QCOMPARE(calls.last(), QString("pool.add_to_other_config pool EMPTY_FOLDERS /a;/empty"));
        QVERIFY(cache->Contains(XenObjectType::Folder, "/a"));

        // A folder and one in it
        calls = run(FolderAction::Delete(&connection, {"/c", "/c/z"}));
        QCOMPARE(calls.size(), 2);
        QVERIFY(calls.contains("vm.remove_from_other_config one folder"));
        QVERIFY(calls.contains("vm.remove_from_other_config two folder"));
        QCOMPARE(folder("one"), QString());
        QVERIFY(!cache->Contains(XenObjectType::Folder, "/c"));

        calls = run(FolderAction::Create(&connection, {"/a", "/new"}));
        QCOMPARE(calls.last(), QString("pool.add_to_other_config pool EMPTY_FOLDERS /a;/empty;/new"));
        QVERIFY(cache->Contains(XenObjectType::Folder, "/new"));
        QCOMPARE(run(FolderAction::Create(&connection, {"/new"})), QStringList("failed: Folder with this name already exists"));
        calls = run(FolderAction::Delete(&connection, {"/a", "/empty", "/new"}));
        QCOMPARE(calls, QStringList("pool.remove_from_other_config pool EMPTY_FOLDERS"));

        // Tags: an object that has the new one already only loses the old one
        auto* renameTag = new GlobalTagAction(&connection, "old", "new");
        QCOMPARE(renameTag->GetApiMethodsToRoleCheck(), QStringList({"vm.remove_tags", "vm.add_tags"}));
        calls = run(renameTag);
        calls.sort();
        QCOMPARE(calls, QStringList({"vm.add_tags one new", "vm.remove_tags one old", "vm.remove_tags two old"}));
        auto* deleteTag = new GlobalTagAction(&connection, "x", QString());
        QCOMPARE(deleteTag->GetApiMethodsToRoleCheck(), QStringList("vm.remove_tags"));
        calls = run(deleteTag);
        calls.sort();
        QCOMPARE(calls, QStringList({"vm.remove_tags one x", "vm.remove_tags three x"}));
    }

    void refusedCallsNameTheRoles()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   QVector<TransportTestServer::Reply>{TransportTestServer::Login} + QVector<TransportTestServer::Reply>(8, TransportTestServer::PermissionFailure));
        server.setPermissions({"vm-operator", "vm.start"});
        server.setKeepAlive();
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        QCOMPARE(session.UserFriendlyName(), QString("test"));

        const auto refused = [&connection]()
        {
            DelegatedAsyncOperation operation(&connection, "Check", "", true, [](DelegatedAsyncOperation* self)
            {
                XenAPI::VM::assert_agile(self->GetSession(), "OpaqueRef:vm");
            });
            operation.RunAsync();
            if (!QTest::qWaitFor([&operation]() { return operation.GetState() > AsyncOperation::Running; }, 10000))
                return QString("not finished");
            QThreadPool::globalInstance()->waitForDone(5000);
            return operation.GetState() == AsyncOperation::Failed ? operation.GetErrorMessage() : QString("not refused");
        };

        // The roles aren't loaded yet: at least say what was refused
        QCOMPARE(refused(), QString("Your current role is not authorized to perform this action.\nAction: VM.assert_agile"));

        fillRoles(connection.GetCache());
        connection.GetCache()->Update(XenObjectType::Role, "OpaqueRef:vm.assert_agile", QVariantMap{{"name_label", "vm.assert_agile"}, {"subroles", QVariantList()}});
        connection.GetCache()->Update(XenObjectType::Role, "OpaqueRef:pool-operator",
                                      QVariantMap{{"name_label", "pool-operator"}, {"subroles", QVariantList{"OpaqueRef:vm.assert_agile"}}});
        const QString expected = "Your current role is not authorized to perform this action.\nCurrent Role: VM Operator\nAuthorized Roles: Pool Operator";
        QCOMPARE(refused(), expected);

        // The code is still there for those that look for it, and other failures stay as they are
        Failure failure(QStringList{Failure::RBAC_PERMISSION_DENIED, "VM.assert_agile", "Permission denied"});
        Failure::ParseRBACFailure(failure, &connection, &session);
        QCOMPARE(failure.message(), expected);
        QCOMPARE(QString::fromUtf8(failure.what()), expected);
        QCOMPARE(failure.errorCode(), QString("RBAC_PERMISSION_DENIED"));
        Failure other(QStringList{Failure::HOST_OFFLINE, "VM.assert_agile"});
        const QString before = other.message();
        Failure::ParseRBACFailure(other, &connection, &session);
        QCOMPARE(other.message(), before);
    }

    void hostActionsStopWhenTheyShould()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        // "Async.x" gives the task "x"; the one in failing fails, the one in cancelling is cancelled
        QMutex mutex;
        QString failing, cancelling;
        QStringList calls;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& result)
        {
            QMutexLocker locker(&mutex);
            if (method.startsWith("session.") || method == "pool.get_all_records")
                return false;
            calls.append(method);
            if (method.startsWith("Async."))
                result = method.mid(6);
            else if (method == "task.get_record" && params.at(1).toString() == failing)
                result = QJsonObject{{"status", "failure"}, {"progress", 1.0}, {"error_info", QJsonArray{"HOST_NOT_ENOUGH_FREE_MEMORY", "1024", "512"}}};
            else if (method == "task.get_record")
                result = QJsonObject{{"status", params.at(1).toString() == cancelling ? "cancelled" : "success"}, {"progress", 1.0}};
            else if (method == "pool.ha_compute_hypothetical_max_host_failures_to_tolerate")
                result = "1";
            else
                result = "";
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        const auto setPool = [cache](bool ha)
        {
            cache->Update(XenObjectType::Pool, "pool", QVariantMap{{"name_label", "P"}, {"master", "other"}, {"ha_enabled", ha}, {"ha_host_failures_to_tolerate", 1}});
        };
        const auto setHost = [cache](const QVariantMap& otherConfig)
        {
            cache->Update(XenObjectType::Host, "host", QVariantMap{{"name_label", "H"}, {"uuid", "host"}, {"enabled", true},
                {"resident_VMs", QVariantList{"dom0", "vm"}}, {"other_config", otherConfig}});
        };
        setPool(false);
        setHost({});
        cache->Update(XenObjectType::VM, "dom0", QVariantMap{{"uuid", "dom0"}, {"is_control_domain", true}, {"power_state", "Running"}, {"resident_on", "host"}});
        cache->Update(XenObjectType::VM, "vm", QVariantMap{{"uuid", "vm"}, {"name_label", "V"}, {"power_state", "Running"}, {"resident_on", "host"},
            {"allowed_operations", QVariantList{"clean_shutdown"}}});
        const QSharedPointer<Host> host = cache->ResolveObject<Host>(XenObjectType::Host, "host");
        QVERIFY(host && host->HasRunningVMs());

        const auto run = [&](AsyncOperation& operation, const QString& failingTask = QString(), const QString& cancelledTask = QString())
        {
            {
                QMutexLocker locker(&mutex);
                failing = failingTask;
                cancelling = cancelledTask;
                calls.clear();
            }
            operation.RunAsync();
            const bool finished = QTest::qWaitFor([&operation]() { return operation.GetState() > AsyncOperation::Running; }, 20000);
            QThreadPool::globalInstance()->waitForDone(20000);
            QMutexLocker locker(&mutex);
            return finished ? calls : QStringList("not finished");
        };

        // A VM that can't be shut down keeps the server from being switched off
        {
            ShutdownHostAction action(host);
            const QStringList made = run(action, "VM.clean_shutdown");
            QVERIFY(made.contains("Async.VM.clean_shutdown") && made.contains("host.enable"));
            QVERIFY(!made.contains("Async.host.shutdown"));
            QCOMPARE(action.GetState(), AsyncOperation::Failed);
            QCOMPARE(action.GetErrorDetails().value(0), QString("HOST_NOT_ENOUGH_FREE_MEMORY"));
            QVERIFY(action.GetErrorMessage().startsWith("Failed to shutdown host: "));
        }
        {
            RebootHostAction action(host);
            const QStringList made = run(action, QString(), "VM.clean_shutdown");
            QVERIFY(!made.contains("Async.host.reboot"));
            QCOMPARE(action.GetState(), AsyncOperation::Cancelled);
            QVERIFY(!action.HasError());
        }
        {
            RebootHostAction action(host);
            QVERIFY(run(action).contains("Async.host.reboot"));
            QCOMPARE(action.GetState(), AsyncOperation::Completed);
        }

        // Evacuation: the error's code is kept, no other coordinator is appointed, and the server is enabled again
        {
            EvacuateHostAction action(host, host);
            const QStringList made = run(action, "host.evacuate");
            QVERIFY(!made.contains("Async.pool.designate_new_master") && made.contains("Async.host.enable"));
            QCOMPARE(action.GetState(), AsyncOperation::Failed);
            QCOMPARE(action.GetErrorDetails().value(0), QString("HOST_NOT_ENOUGH_FREE_MEMORY"));
        }
        {
            EvacuateHostAction action(host);
            QVERIFY(!run(action, "host.disable").contains("Async.host.evacuate"));
            QCOMPARE(action.GetState(), AsyncOperation::Failed);
        }

        // HA would have to tolerate fewer failures, and the user says no: nothing is touched
        setPool(true);
        int asked = 0;
        const auto decline = [&asked](QSharedPointer<Pool>, qint64 current, qint64 target)
        {
            ++asked;
            return current == 1 && target == 0;
        };
        const auto untouched = [](const QStringList& made)
        {
            return made.filter(QRegularExpression("^(Async|host|pool\\.set)")).isEmpty() && made.size() == 1;
        };
        {
            EvacuateHostAction evacuate(host, {}, decline);
            QVERIFY(untouched(run(evacuate)));
            QCOMPARE(evacuate.GetState(), AsyncOperation::Cancelled);
            ShutdownHostAction shutdown(host, decline);
            QVERIFY(untouched(run(shutdown)));
            QCOMPARE(shutdown.GetState(), AsyncOperation::Cancelled);
            RebootHostAction reboot(host, decline);
            QVERIFY(untouched(run(reboot)));
            QCOMPARE(reboot.GetState(), AsyncOperation::Cancelled);
            QCOMPARE(asked, 3);
        }
        setPool(false);

        // Exiting maintenance mode brings back what was written down, also by XenCenter
        cache->Update(XenObjectType::VM, "away", QVariantMap{{"uuid", "away"}, {"power_state", "Running"}, {"resident_on", "other"}});
        cache->Update(XenObjectType::VM, "off", QVariantMap{{"uuid", "off"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::VM, "asleep", QVariantMap{{"uuid", "asleep"}, {"power_state", "Suspended"}});
        setHost({{"MAINTENANCE_MODE", "true"}, {"MAINTENANCE_MODE_EVACUATED_VMS_MIGRATED", "vm,away,gone"},
                 {"MAINTENANCE_MODE_EVACUATED_VMS_HALTED", "off,asleep"}, {"MAINTENANCE_MODE_EVACUATED_VMS_SUSPENDED", "asleep"}});
        QVERIFY(host->MaintenanceMode());
        QCOMPARE(host->GetMigratedEvacuatedVMs().size(), 2);
        QCOMPARE(host->GetHaltedEvacuatedVMs().size(), 1); // The other one isn't halted
        QCOMPARE(host->GetSuspendedEvacuatedVMs().size(), 1);
        {
            EnableHostAction action(host, true);
            const QStringList made = run(action);
            QCOMPARE(action.GetState(), AsyncOperation::Completed);
            QCOMPARE(made.count("Async.VM.pool_migrate"), 1); // One of the two is here already
            QCOMPARE(made.count("Async.VM.start_on"), 1);
            QCOMPARE(made.count("Async.VM.resume_on"), 1);
            QCOMPARE(made.count("host.remove_from_other_config"), 4);
        }
        {
            EnableHostAction action(host, false);
            QVERIFY(run(action).filter("Async.VM").isEmpty());
        }
    }

    void refusedOperationsAskForAnotherLogin()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setPermissions({"vm-operator", "vm.start"});
        server.setKeepAlive();
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        QVERIFY(!session.IsLocalSuperuser());
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        fillRoles(connection.GetCache());

        std::atomic_int asked{0}, ran{0};
        std::atomic_bool accept{false};
        QMutex mutex;
        QStringList allowed;
        QString askedTitle, sessionId;
        AsyncOperation::SetElevatedLoginHandler([&](const QList<QSharedPointer<Role>>& roles, XenConnection* on, const QString& title, AsyncOperation::ElevatedLogin& login)
        {
            QMutexLocker locker(&mutex);
            ++asked;
            allowed.clear();
            for (const QSharedPointer<Role>& role : roles)
                allowed.append(role->GetName());
            askedTitle = on == &connection ? title : "wrong connection";
            login = {"admin", "secret", "OpaqueRef:elevated-session"};
            return accept.load();
        });
        const auto noHandler = qScopeGuard([]() { AsyncOperation::SetElevatedLoginHandler({}); });

        const auto make = [&](const QString& title, const QString& method)
        {
            auto* action = new DelegatedAsyncOperation(&connection, title, "", true, [&](DelegatedAsyncOperation* self)
            {
                ++ran;
                QMutexLocker locker(&mutex);
                sessionId = self->GetSession()->GetSessionID();
            });
            action->AddApiMethodToRoleCheck(method);
            return action;
        };
        const auto run = [](AsyncOperation* action)
        {
            action->RunAsync();
            // Its thread has to be done with it before it is deleted
            return QTest::qWaitFor([action]() { return action->GetState() > AsyncOperation::Running; }, 10000)
                && QThreadPool::globalInstance()->waitForDone(5000);
        };
        const auto elevatedCalls = [&server](const QString& method)
        {
            int count = 0;
            for (const QJsonObject& request : server.recordedRequests())
            {
                if (request.value("method").toString() == method && request.value("params").toArray().first().toString() == "OpaqueRef:elevated-session")
                    ++count;
            }
            return count;
        };

        // The role is enough
        const std::unique_ptr<AsyncOperation> own(make("Start", "VM.start"));
        QVERIFY(run(own.get()));
        QCOMPARE(own->GetState(), AsyncOperation::Completed);
        QCOMPARE(asked.load(), 0);
        QVERIFY(!own->IsElevated());
        QCOMPARE(sessionId, session.GetSessionID());

        // It is not, and the user doesn't have another login
        ran = 0;
        const std::unique_ptr<AsyncOperation> refused(make("Create", "SR.create"));
        QSignalSpy cancelled(refused.get(), &AsyncOperation::cancelled);
        QVERIFY(run(refused.get()));
        QCOMPARE(refused->GetState(), AsyncOperation::Cancelled);
        QTRY_COMPARE(cancelled.count(), 1);
        QCOMPARE(asked.load(), 1);
        QCOMPARE(ran.load(), 0);
        QCOMPARE(allowed, QStringList("pool-admin"));
        QCOMPARE(askedTitle, QString("Create"));

        // The other login is used for this operation only, and logged out after it
        accept = true;
        const std::unique_ptr<AsyncOperation> elevated(make("Create", "SR.create"));
        QVERIFY(run(elevated.get()));
        QCOMPARE(elevated->GetState(), AsyncOperation::Completed);
        QCOMPARE(asked.load(), 2);
        QCOMPARE(ran.load(), 1);
        QVERIFY(elevated->IsElevated());
        QCOMPARE(sessionId, QString("OpaqueRef:elevated-session"));
        QTRY_COMPARE_WITH_TIMEOUT(elevatedCalls("session.logout"), 1, 5000);
        QCOMPARE(session.GetSessionID(), QString("OpaqueRef:test-session"));

        // Whoever passes a session has checked it
        const std::unique_ptr<AsyncOperation> member(make("Create", "SR.create"));
        member->RunSync(&session);
        QCOMPARE(member->GetState(), AsyncOperation::Completed);
        QCOMPARE(asked.load(), 2);

        // Groups ask once, for all their members
        for (bool parallel : {false, true})
        {
            for (bool accepted : {false, true})
            {
                accept = accepted;
                asked = 0;
                ran = 0;
                const QList<AsyncOperation*> members{make("a", "VM.start"), make("b", "SR.create"), make("c", "SR.create")};
                const std::unique_ptr<MultipleAction> group(parallel
                    ? new ParallelAction("Group", "", "Done", members, &connection, true)
                    : new MultipleAction(&connection, "Group", "", "Done", members, true));
                QVERIFY(run(group.get()));
                QCOMPARE(group->GetState(), accepted ? AsyncOperation::Completed : AsyncOperation::Cancelled);
                QCOMPARE(asked.load(), 1);
                QCOMPARE(ran.load(), accepted ? 3 : 0);
                QCOMPARE(askedTitle, QString("Group"));
                if (accepted)
                    QCOMPARE(sessionId, QString("OpaqueRef:elevated-session"));
                // Members hear about it although they are never started
                for (const AsyncOperation* operation : members)
                    QCOMPARE(operation->GetState(), accepted ? AsyncOperation::Completed : AsyncOperation::Cancelled);
            }
        }
        QTRY_COMPARE_WITH_TIMEOUT(elevatedCalls("session.logout"), 3, 5000);

        // The other user's task is cancelled with their login
        accept = true;
        QSemaphore started, mayFinish;
        auto* task = new DelegatedAsyncOperation(&connection, "Task", "", true, [&](DelegatedAsyncOperation* self)
        {
            self->SetRelatedTaskRef("OpaqueRef:task");
            self->SetCanCancel(true);
            started.release();
            mayFinish.tryAcquire(1, 10000);
            throw AsyncOperation::CancelledException();
        });
        const std::unique_ptr<AsyncOperation> taskOwner(task);
        task->AddApiMethodToRoleCheck("SR.create");
        task->RunAsync();
        QVERIFY(QTest::qWaitFor([&started]() { return started.tryAcquire(); }, 10000));
        task->Cancel();
        QCOMPARE(task->GetState(), AsyncOperation::Running); // It is still at it
        QVERIFY(!task->CanCancel());
        mayFinish.release();
        QCOMPARE(elevatedCalls("task.cancel"), 1);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QCOMPARE(task->GetState(), AsyncOperation::Cancelled);
        QTRY_COMPARE_WITH_TIMEOUT(elevatedCalls("session.logout"), 4, 5000);

        // Without anyone to ask, the server decides
        AsyncOperation::SetElevatedLoginHandler({});
        const std::unique_ptr<AsyncOperation> unattended(make("Create", "SR.create"));
        QVERIFY(run(unattended.get()));
        QCOMPARE(unattended->GetState(), AsyncOperation::Completed);
        QVERIFY(!unattended->IsElevated());

        connection.SetSession(nullptr);
        connection.EndConnect();
    }

    void wlbReasonsAreReadable()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:a", QVariantMap{{"name_label", "a"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:b", QVariantMap{{"name_label", "b"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"resident_on", "OpaqueRef:a"}});
        QSharedPointer<VM> vm = cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:vm");
        QSharedPointer<Host> b = cache->ResolveObject<Host>(XenObjectType::Host, "OpaqueRef:b");
        QSharedPointer<Host> c(new Host(&connection, "OpaqueRef:c"));

        QHash<QSharedPointer<VM>, QHash<QSharedPointer<Host>, QStringList>> recommendations;
        recommendations[vm][b] = QStringList{"HOST_NOT_ENOUGH_FREE_MEMORY", "1024", "512"};
        WlbRecommendations wlb({vm}, recommendations);

        // A XenAPI error is shown as its friendly text (C# new Failure(rec).ShortMessage)
        const QString reason = wlb.GetStarRating(b).CantRunReasons.value(vm);
        QVERIFY(!reason.isEmpty());
        QVERIFY(!reason.contains("HOST_NOT_ENOUGH_FREE_MEMORY"));

        // No recommendation for a host: it is not live
        const WlbRecommendation none = wlb.GetStarRating(c);
        QVERIFY(!none.CanRunByVM.value(vm, true));
        QCOMPARE(none.CantRunReasons.value(vm), QString("Host not live"));
    }

    void haTextUsesFriendlyPriorities()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:r", QVariantMap{{"name_label", "r"}, {"ha_restart_priority", "restart"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:b", QVariantMap{{"name_label", "b"}, {"ha_restart_priority", "best-effort"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:n", QVariantMap{{"name_label", "n"}, {"ha_restart_priority", ""}});
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"name_label", "p"}, {"ha_enabled", true}, {"ha_plan_exists_for", 1}});

        // C# Helpers.RestartPriorityI18n via the Label-VM.ha_restart_priority friendly names
        auto text = [cache](const QString& ref)
        {
            return XenSearch::PropertyAccessorHelper::GetVMHAStatus(cache->ResolveObject<VM>(XenObjectType::VM, ref).data());
        };
        QCOMPARE(text("OpaqueRef:r"), QString("Restart"));
        QCOMPARE(text("OpaqueRef:b"), QString("Restart if possible"));
        QCOMPARE(text("OpaqueRef:n"), QString("Do not restart"));

        Pool* pool = cache->ResolveObject<Pool>(XenObjectType::Pool, "OpaqueRef:p").data();
        QCOMPARE(XenSearch::PropertyAccessorHelper::GetPoolHAStatus(pool), QString("1 failure tolerated"));
    }

    void bondedServersCannotJoinAPool_data()
    {
        QTest::addColumn<QVariantMap>("extra"); // An interface besides the two network cards
        QTest::addColumn<bool>("onlyPhysical");
        QTest::addColumn<bool>("compatible");
        QTest::newRow("only network cards") << QVariantMap() << true << true;
        QTest::newRow("bond") << QVariantMap{{"device", "bond0"}, {"VLAN", -1}, {"physical", false}, {"management", true}, {"bond_master_of", QVariantList{"OpaqueRef:bond"}}} << false << false;
        QTest::newRow("management on a VLAN") << QVariantMap{{"device", "eth0"}, {"VLAN", 5}, {"physical", false}, {"management", true}} << false << true;
        QTest::newRow("another VLAN") << QVariantMap{{"device", "eth0"}, {"VLAN", 5}, {"physical", false}, {"management", false}} << false << false;
    }

    void bondedServersCannotJoinAPool()
    {
        QFETCH(QVariantMap, extra);
        QFETCH(bool, onlyPhysical);
        QFETCH(bool, compatible);
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        for (const QString& n : {QString("eth0"), QString("eth1")})
            cache->Update(XenObjectType::PIF, "OpaqueRef:" + n, QVariantMap{{"device", n}, {"VLAN", -1}, {"physical", true}});
        if (!extra.isEmpty())
            cache->Update(XenObjectType::PIF, "OpaqueRef:extra", extra);
        QCOMPARE(PoolJoinRules::HasSupporterAnyNonPhysicalPif(&connection), !onlyPhysical);
        QCOMPARE(PoolJoinRules::HasCompatibleManagementInterface(&connection), compatible);
    }

    void storageMigrationNeedsTheDriver()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const auto setVersion = [cache](const QString& platform)
        {
            cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"master", "OpaqueRef:h"}});
            cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"software_version", QVariantMap{{"platform_version", platform}}}});
        };
        const QMap<QString, QStringList> drivers{{"nfs", {"VDI_CREATE", "VDI_SNAPSHOT", "VDI_MIRROR"}}, {"old", {"VDI_CREATE", "VDI_SNAPSHOT"}}, {"raw", {"VDI_CREATE", "VDI_MIRROR"}}};
        for (auto it = drivers.begin(); it != drivers.end(); ++it)
            cache->Update(XenObjectType::SM, "OpaqueRef:sm-" + it.key(), QVariantMap{{"type", it.key()}, {"capabilities", it.value()}});
        const auto supported = [cache](const QString& type, const QString& content = "user")
        {
            cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"type", type}, {"content_type", content}});
            return cache->ResolveObject<SR>("OpaqueRef:sr")->SupportsStorageMigration();
        };
        setVersion("3.2.1");
        QVERIFY(supported("nfs"));
        QVERIFY(!supported("nfs", "iso"));
        QVERIFY(!supported("old"));
        QVERIFY(!supported("raw"));
        QVERIFY(!supported("unknown"));
        setVersion("2.1.0"); // VDI_MIRROR didn't exist yet
        QVERIFY(supported("old"));
        QVERIFY(!supported("raw"));
    }

    void ovfIsOnlyEncryptedWithASecuritySection_data()
    {
        QTest::addColumn<QString>("content");
        QTest::addColumn<bool>("encrypted");
        QTest::newRow("nothing") << "" << false;
        QTest::newRow("licence text") << "<ovf:EulaSection><ovf:Info>i</ovf:Info><ovf:License>Contains encryption technology, see SecuritySection</ovf:License></ovf:EulaSection>" << false;
        QTest::newRow("section") << "<ovf:SecuritySection><ovf:Info>i</ovf:Info></ovf:SecuritySection>" << true;
        QTest::newRow("section, other namespace") << "<SecuritySection xmlns=\"http://www.vmware.com/schema/ovf/1/envelope\"/>" << true;
        QTest::newRow("section by type") << "<ovf:Section xsi:type=\"ovf:SecuritySection_Type\"/>" << true;
        QTest::newRow("another section by type") << "<ovf:Section xsi:type=\"ovf:EulaSection_Type\"/>" << false;
    }

    void ovfIsOnlyEncryptedWithASecuritySection()
    {
        QFETCH(QString, content);
        QFETCH(bool, encrypted);
        const OvfPackage package = OvfPackage::FromXml(QString("<?xml version=\"1.0\"?><ovf:Envelope xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\" "
            "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"><ovf:References/>%1<ovf:VirtualSystem ovf:id=\"vm\"><ovf:Info>i</ovf:Info>"
            "<ovf:Name>Encryption server</ovf:Name></ovf:VirtualSystem></ovf:Envelope>").arg(content));
        QVERIFY(package.IsValid());
        QCOMPARE(package.HasEncryption(), encrypted);
    }

    void srReadCachingFollowsSmAndODirect()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::SM, "OpaqueRef:sm-nfs", QVariantMap{{"type", "nfs"}, {"features", QVariantMap{{"VDI_READ_CACHING", 2}}}});
        cache->Update(XenObjectType::SM, "OpaqueRef:sm-lvm", QVariantMap{{"type", "lvm"}, {"features", QVariantMap{{"SR_TRIM", 2}}}});
        cache->Update(XenObjectType::SR, "OpaqueRef:on", QVariantMap{{"type", "nfs"}, {"other_config", QVariantMap()}});
        cache->Update(XenObjectType::SR, "OpaqueRef:off", QVariantMap{{"type", "nfs"}, {"other_config", QVariantMap{{"o_direct", "true"}}}});
        cache->Update(XenObjectType::SR, "OpaqueRef:lvm", QVariantMap{{"type", "lvm"}, {"other_config", QVariantMap()}});

        // C# SR.SupportsReadCaching (Stockholm or later: the SM's VDI_READ_CACHING) and GetReadCachingEnabled
        auto sr = [cache](const QString& ref) { return cache->ResolveObject<SR>(XenObjectType::SR, ref); };
        QVERIFY(sr("OpaqueRef:on")->SupportsReadCaching());
        QVERIFY(sr("OpaqueRef:on")->GetReadCachingEnabled());
        QVERIFY(!sr("OpaqueRef:off")->GetReadCachingEnabled());
        QVERIFY(!sr("OpaqueRef:lvm")->SupportsReadCaching());
        QVERIFY(!sr("OpaqueRef:lvm")->GetReadCachingEnabled());
    }

    void usbHelpersMatchCsharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::PUSB, "OpaqueRef:named", QVariantMap{{"description", "Flash drive"}, {"vendor_id", "0781"}, {"product_id", "5567"}});
        cache->Update(XenObjectType::PUSB, "OpaqueRef:bare", QVariantMap{{"description", ""}, {"vendor_id", "0781"}, {"product_id", "5567"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:old", QVariantMap{{"platform", QVariantMap()}});
        cache->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"platform", QVariantMap{{"device-model", "qemu-upstream-compat"}}}});

        QCOMPARE(cache->ResolveObject<PUSB>(XenObjectType::PUSB, "OpaqueRef:named")->Description(), QString("Flash drive"));
        QCOMPARE(cache->ResolveObject<PUSB>(XenObjectType::PUSB, "OpaqueRef:bare")->Description(), QString("Vendor: 0781; Product: 5567"));
        QVERIFY(!cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:old")->UsingUpstreamQemu());
        QVERIFY(cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:new")->UsingUpstreamQemu());
    }

    void cloudConfigDriveFoundThroughVbds()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VDI, "OpaqueRef:disk", QVariantMap{{"other_config", QVariantMap()}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:drive", QVariantMap{{"other_config", QVariantMap{{"config-drive", "True"}}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:vbd1", QVariantMap{{"VDI", "OpaqueRef:disk"}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:vbd2", QVariantMap{{"VDI", "OpaqueRef:drive"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:with", QVariantMap{{"is_a_template", false}, {"VBDs", QVariantList{"OpaqueRef:vbd1", "OpaqueRef:vbd2"}}});
        cache->Update(XenObjectType::VM, "OpaqueRef:without", QVariantMap{{"is_a_template", false}, {"VBDs", QVariantList{"OpaqueRef:vbd1"}}});

        // C# VM.CloudConfigDrive / CanHaveCloudConfigDrive (config-drive compared case-insensitively)
        QSharedPointer<VM> with = cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:with");
        QSharedPointer<VM> without = cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:without");
        QVERIFY(with->CloudConfigDrive());
        QCOMPARE(with->CloudConfigDrive()->OpaqueRef(), QString("OpaqueRef:drive"));
        QVERIFY(with->CanHaveCloudConfigDrive());
        QVERIFY(!without->CloudConfigDrive());
        QVERIFY(!without->CanHaveCloudConfigDrive());
    }

    void subjectsAreCachedAndDescribed()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        // Event classes are lower-case names; "subject" must map to the Subject type
        QCOMPARE(XenObject::TypeFromString("subject"), XenObjectType::Subject);
        cache->Update(XenObjectType::Subject, "OpaqueRef:s", QVariantMap{
            {"subject_identifier", "S-1-5-21-1"},
            {"roles", QVariantList{"OpaqueRef:role"}},
            {"other_config", QVariantMap{{"subject-name", "CORP\\admins"}, {"subject-displayname", "Admins"},
                                         {"subject-is-group", "True"}, {"subject-sid", "S-1-5-21-1"},
                                         {"subject-account-disabled", "false"}}}});

        QSharedPointer<Subject> subject = Subject::GetBySID(&connection, "S-1-5-21-1");
        QVERIFY(subject);
        QCOMPARE(subject->GetName(), QString("CORP\\admins"));
        QCOMPARE(subject->DisplayName(), QString("Admins"));
        QVERIFY(subject->IsGroup());  // C# bool.TryParse is case-insensitive
        QCOMPARE(subject->RoleRefs(), QStringList({"OpaqueRef:role"}));
        QVERIFY(!Subject::GetBySID(&connection, "S-1-5-21-2"));

        // C# Subject.ExtractKvpInfo: headings, a blank line, then friendly key/value pairs
        const auto kvp = Subject::ExtractKvpInfo(subject->GetOtherConfig());
        QCOMPARE(kvp.size(), 4);
        QCOMPARE(kvp.at(0).first, QString("Admins"));
        QCOMPARE(kvp.at(1).first, QString("CORP\\admins"));
        QCOMPARE(kvp.at(2), qMakePair(QString(), QString()));
        QVERIFY(kvp.at(3).first.endsWith(": "));
        QCOMPARE(kvp.at(3).second, QString("No"));
    }

    void vmssNextRunTimesMatchCsharp()
    {
        // Wednesday 2026-11-18 10:20, a wall-clock time
        const QDateTime now(QDate(2026, 11, 18), QTime(10, 20), Qt::UTC);

        QCOMPARE(VMSS::GetHourlyDate(now, 30), QDateTime(QDate(2026, 11, 18), QTime(10, 30), Qt::UTC));
        QCOMPARE(VMSS::GetHourlyDate(now, 15), QDateTime(QDate(2026, 11, 18), QTime(11, 15), Qt::UTC));
        QCOMPARE(VMSS::GetDailyDate(now, 0, 9), QDateTime(QDate(2026, 11, 19), QTime(9, 0), Qt::UTC));
        QCOMPARE(VMSS::GetDailyDate(now, 45, 23), QDateTime(QDate(2026, 11, 18), QTime(23, 45), Qt::UTC));

        // Monday and Wednesday at 9:00: today's run has passed, so next Monday, then next Wednesday
        const QList<int> days = VMSS::ScheduleDays(QVariantMap{{"days", "wednesday,Monday"}});
        QCOMPARE(days, QList<int>({Qt::Wednesday, Qt::Monday}));
        const QList<QDateTime> weekly = VMSS::GetWeeklyDates(now, 0, 9, days);
        QCOMPARE(weekly.size(), 2);
        QCOMPARE(weekly.at(0), QDateTime(QDate(2026, 11, 23), QTime(9, 0), Qt::UTC));
        QCOMPARE(weekly.at(1), QDateTime(QDate(2026, 11, 25), QTime(9, 0), Qt::UTC));

        QCOMPARE(VMSS::RoundToNearestQuarter(QDateTime(QDate(2026, 1, 1), QTime(10, 7), Qt::UTC)).time(), QTime(10, 0));
        QCOMPARE(VMSS::RoundToNearestQuarter(QDateTime(QDate(2026, 1, 1), QTime(10, 8), Qt::UTC)).time(), QTime(10, 15));
        QCOMPARE(VMSS::RoundToNearestQuarter(QDateTime(QDate(2026, 1, 1), QTime(10, 53), Qt::UTC)).time(), QTime(11, 0));

        XenConnection connection;
        connection.GetCache()->Update(XenObjectType::VMSS, "OpaqueRef:s", QVariantMap{
            {"frequency", "daily"}, {"schedule", QVariantMap{{"hour", "22"}, {"min", "15"}}}});
        QSharedPointer<VMSS> vmss = connection.GetCache()->ResolveObject<VMSS>(XenObjectType::VMSS, "OpaqueRef:s");
        QCOMPARE(vmss->GetNextRunTime(now), QDateTime(QDate(2026, 11, 18), QTime(22, 15), Qt::UTC));

        // An incomplete schedule has no next run
        connection.GetCache()->Update(XenObjectType::VMSS, "OpaqueRef:s", QVariantMap{
            {"frequency", "daily"}, {"schedule", QVariantMap{{"min", "15"}}}});
        QVERIFY(!vmss->GetNextRunTime(now).isValid());
    }

    void connectedElsewhereFindsThePoolByCoordinatorAddress()
    {
        XenConnection* connection = new XenConnection(nullptr);
        XenCache* cache = connection->GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "Production"}, {"master", "OpaqueRef:coord"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:coord", QVariantMap{{"name_label", "coord"}, {"address", "10.0.0.1"}});
        Xen::ConnectionsManager::instance()->AddConnection(connection);

        // C# XenConnection.ConnectedElsewhere: matched on the coordinator's address
        QCOMPARE(XenConnection::ConnectedElsewhere("10.0.0.1"), QString("Production"));
        QCOMPARE(XenConnection::ConnectedElsewhere("10.0.0.2"), QString());

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
    }

    void appliesToIncludesThePool()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}, {"master", "OpaqueRef:host"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"resident_on", "OpaqueRef:host"}, {"power_state", "Running"}});

        // C# ActionBase.SetAppliesTo: a server, or a VM with a home server, also covers the pool
        DelegatedAsyncOperation hostOp(&connection, "t", "d", [](DelegatedAsyncOperation*) {});
        hostOp.SetHost(cache->ResolveObject<Host>(XenObjectType::Host, "OpaqueRef:host"));
        QVERIFY(hostOp.GetAppliesToList().contains("OpaqueRef:pool"));
        QVERIFY(hostOp.GetAppliesToList().contains("OpaqueRef:host"));

        DelegatedAsyncOperation vmOp(&connection, "t", "d", [](DelegatedAsyncOperation*) {});
        vmOp.SetVM(cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:vm"));
        QVERIFY(vmOp.GetAppliesToList().contains("OpaqueRef:pool"));
    }

    void sortComparesLikeCsharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:vm2", QVariantMap{{"name_label", "vm2"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm10", QVariantMap{{"name_label", "vm10"}});
        XenObject* vm2 = cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:vm2").data();
        XenObject* vm10 = cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:vm10").data();

        // C# Sort.Compare: names compare naturally, reversed when descending
        QVERIFY(Sort("name", true).Compare(vm2, vm10) < 0);
        QVERIFY(Sort("name", false).Compare(vm2, vm10) > 0);

        // Plain values (group keys) only order by the name column, as text
        QVERIFY(Sort("name", true).Compare(QVariant("tag2"), QVariant("tag10")) < 0);
        QVERIFY(Sort("name", false).Compare(QVariant("tag2"), QVariant("tag10")) > 0);
        QCOMPARE(Sort("cpu", true).Compare(QVariant("tag2"), QVariant("tag10")), 0);

        // Halted VMs have no CPU value; both missing compares equal, so later sorts decide
        QCOMPARE(Sort("cpu", true).Compare(vm2, vm10), 0);
        QCOMPARE(Sort("nonsense", true).Compare(vm2, vm10), 0);

        // Uptime as a time, not as text, and addresses number by number
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const auto host = [cache, now](const QString& name, int days, const QStringList& addresses)
        {
            QVariantList pifs;
            for (const QString& address : addresses)
            {
                cache->Update(XenObjectType::PIF, "OpaqueRef:" + name + address, QVariantMap{{"IP", address}});
                pifs.append("OpaqueRef:" + name + address);
            }
            cache->Update(XenObjectType::Host, "OpaqueRef:" + name, QVariantMap{{"name_label", name}, {"PIFs", pifs},
                {"other_config", QVariantMap{{"boot_time", QString::number(now - days * 86400)}}}});
            return cache->ResolveObject<Host>(XenObjectType::Host, "OpaqueRef:" + name);
        };
        const QSharedPointer<Host> a = host("a", 2, {"10.0.0.9", "192.168.0.1"});
        const QSharedPointer<Host> b = host("b", 10, {"10.0.0.10", "192.168.0.1"});
        const QSharedPointer<Host> c = host("c", 3, {"10.0.0.10"});
        QVERIFY(Sort("uptime", true).Compare(a.data(), b.data()) < 0);
        QVERIFY(Sort("uptime", false).Compare(a.data(), b.data()) > 0);
        QVERIFY(Sort("ip", true).Compare(a.data(), b.data()) < 0);
        QVERIFY(Sort("ip", true).Compare(b.data(), c.data()) > 0);
        QCOMPARE(Sort("ip", true).Compare(b.data(), b.data()), 0);
    }

    void iqnCheckFindsMissingAndDuplicateIqns()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::HostMetrics, "OpaqueRef:live", QVariantMap{{"live", true}});
        cache->Update(XenObjectType::HostMetrics, "OpaqueRef:dead", QVariantMap{{"live", false}});
        auto host = [cache](const QString& ref, const QString& name, const QString& iqn, const QString& metrics)
        {
            cache->Update(XenObjectType::Host, ref, QVariantMap{{"name_label", name}, {"uuid", ref.mid(10)},
                                                                {"metrics", metrics},
                                                                {"other_config", QVariantMap{{"iscsi_iqn", iqn}}}});
        };
        host("OpaqueRef:a", "a", "iqn.2026-01.com.example:a", "OpaqueRef:live");
        host("OpaqueRef:b", "b", "iqn.2026-01.com.example:a", "OpaqueRef:live");
        host("OpaqueRef:c", "c", "", "OpaqueRef:live");
        host("OpaqueRef:d", "d", "", "OpaqueRef:dead");
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"type", "lvmoiscsi"}});

        XenLib::AlertManager* manager = XenLib::AlertManager::instance();
        manager->ClearAllAlerts();
        const QList<XenConnection*> connections{&connection};
        QVERIFY(XenLib::IqnAlert::IsIscsiUsed(connections));

        // C# HelpersGUI.PerformIQNCheck: live servers without an IQN, and the later server of a
        // shared IQN, naming the first; running it again adds nothing
        XenLib::IqnAlert::PerformCheck(connections);
        XenLib::IqnAlert::PerformCheck(connections);
        QList<XenLib::Alert*> alerts = manager->GetAllAlerts();
        QCOMPARE(alerts.size(), 2);

        auto* missing = qobject_cast<XenLib::MissingIqnAlert*>(alerts.at(0));
        auto* duplicate = qobject_cast<XenLib::DuplicateIqnAlert*>(alerts.at(1));
        QVERIFY(missing && duplicate);
        QCOMPARE(missing->AppliesTo(), QString("c"));
        QCOMPARE(duplicate->GetDescription(),
                 QString("b has an iSCSI-IQN (iqn.2026-01.com.example:a) which already exists on a. "
                         "This could cause problems with iSCSI storage on this network."));
        QCOMPARE(duplicate->GetFixLinkText(), QString("Edit IQN"));

        missing->Dismiss();
        QCOMPARE(manager->GetAllAlerts().size(), 1);
        manager->ClearAllAlerts();
    }

    void nrpeConfigurationParsesPluginOutput()
    {
        NRPEHostConfiguration config;
        config.ParseGeneralConfiguration("allowed_hosts: 127.0.0.1,::1,10.0.0.5,nagios.example.com\ndebug: 1\nssl_logging: 0x2f\n");
        QCOMPARE(config.allowHosts, QString("10.0.0.5,nagios.example.com"));
        QVERIFY(config.debug);
        QVERIFY(config.sslLogging);

        // Only the local addresses: no monitoring servers (C# shows its placeholder)
        NRPEHostConfiguration local;
        local.ParseGeneralConfiguration("allowed_hosts: 127.0.0.1,::1,\ndebug: 0\nssl_logging: 0x00");
        QCOMPARE(local.allowHosts, QString());
        QVERIFY(!local.debug);
        QVERIFY(!local.sslLogging);

        config.ParseThresholds("check_cpu warning threshold - 50 critical threshold - 80\n"
                               "check_load warning threshold - 1.5,1.5,1.5 critical threshold - 3,3,3\n");
        QCOMPARE(config.checks.size(), 2);
        QCOMPARE(config.checks.value("check_cpu").warningThreshold, QString("50"));
        QCOMPARE(config.checks.value("check_cpu").criticalThreshold, QString("80"));
        QCOMPARE(config.checks.value("check_load").criticalThreshold, QString("3,3,3"));

        // C# Equals: a check only one side has doesn't count
        NRPEHostConfiguration other = config;
        other.checks.remove("check_load");
        QVERIFY(config == other);
        other.checks["check_cpu"].criticalThreshold = "90";
        QVERIFY(config != other);
    }

    void alertManagerAllowsCallbacksFromItsSignals()
    {
        // Receivers call back into the manager (the alert list rebuilds from it); with the
        // lock held while emitting, as before, every one of these calls deadlocked
        XenLib::AlertManager* manager = XenLib::AlertManager::instance();
        manager->ClearAllAlerts();
        XenConnection connection;
        auto makeAlert = [&connection](const QString& ref)
        {
            return new XenLib::MessageAlert(&connection, QVariantMap{{"opaque_ref", ref}, {"name", "TEST"}, {"uuid", ref},
                                                                     {"priority", 3}, {"timestamp", 0}});
        };

        int callbacks = 0;
        QObject receiver;
        QObject::connect(manager, &XenLib::AlertManager::collectionChanged, &receiver, [&]()
        {
            callbacks++;
            manager->NonDismissingAlertCount();
            manager->GetAllAlerts();
        });
        QObject::connect(manager, &XenLib::AlertManager::alertRemoved, &receiver, [&](XenLib::Alert*)
        {
            manager->FindAlert(QStringLiteral("none"));
        });

        manager->AddAlerts({makeAlert("OpaqueRef:a"), makeAlert("OpaqueRef:b"), makeAlert("OpaqueRef:c")});
        QCOMPARE(manager->AlertCount(), 3);

        manager->RemoveAlert(manager->GetAllAlerts().first());
        QCOMPARE(manager->AlertCount(), 2);

        // The predicate may use the manager too
        manager->RemoveAlerts([manager](XenLib::Alert* alert)
        {
            return manager->FindAlert(alert->GetUUID()) == alert;
        });
        QCOMPARE(manager->AlertCount(), 0);
        QVERIFY(callbacks >= 3);

        manager->ClearAllAlerts();
    }

    void vncDesMatchesStandardVectors()
    {
        // FIPS 46 / textbook vectors
        QCOMPARE(VncDes::EncryptBlock(QByteArray::fromHex("133457799BBCDFF1"), QByteArray::fromHex("0123456789ABCDEF")).toHex().toUpper(),
                 QByteArray("85E813540F0AB405"));
        QCOMPARE(VncDes::EncryptBlock(QByteArray::fromHex("0000000000000000"), QByteArray::fromHex("0000000000000000")).toHex().toUpper(),
                 QByteArray("8CA64DE9C1B123A7"));

        // VNC: each key byte bit-reversed, only the first 8 characters count, ECB over 16 bytes
        const QByteArray challenge = QByteArray::fromHex("0123456789ABCDEF0123456789ABCDEF");
        const QByteArray response = VncDes::ChallengeResponse(challenge, QString::fromLatin1("\xC8\x2C\xEA\x9E\xD9\x3D\xFB\x8F"));
        QCOMPARE(response.size(), 16);
        QCOMPARE(response.left(8).toHex().toUpper(), QByteArray("85E813540F0AB405")); // reversed 13 34 57 79 9B BC DF F1
        QCOMPARE(response.mid(8), response.left(8));
        QCOMPARE(VncDes::ChallengeResponse(challenge, "password"), VncDes::ChallengeResponse(challenge, "password-and-more"));
        QVERIFY(VncDes::ChallengeResponse(challenge, "password") != VncDes::ChallengeResponse(challenge, "Password"));
    }

    void hostTellsDom0FromDriverDomains()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        // The driver domain comes first: dom0 must not be "the first control domain"
        cache->Update(XenObjectType::VM, "OpaqueRef:driver", QVariantMap{{"is_control_domain", true}, {"domid", 3}});
        cache->Update(XenObjectType::VM, "OpaqueRef:dom0", QVariantMap{{"is_control_domain", true}, {"domid", 0}});
        cache->Update(XenObjectType::VM, "OpaqueRef:guest", QVariantMap{{"is_control_domain", false}, {"domid", 5}});
        QVariantMap hostData{{"resident_VMs", QVariantList{"OpaqueRef:driver", "OpaqueRef:dom0", "OpaqueRef:guest"}}};
        cache->Update(XenObjectType::Host, "OpaqueRef:host", hostData);
        QSharedPointer<Host> host = cache->ResolveObject<Host>(XenObjectType::Host, "OpaqueRef:host");
        QVERIFY(host);

        QCOMPARE(host->ControlDomainZero()->OpaqueRef(), QString("OpaqueRef:dom0"));
        QCOMPARE(host->OtherControlDomains().size(), 1);
        QCOMPARE(host->OtherControlDomains().first()->OpaqueRef(), QString("OpaqueRef:driver"));

        // control_domain, when the host reports it, decides
        hostData["control_domain"] = "OpaqueRef:dom0";
        cache->Update(XenObjectType::Host, "OpaqueRef:host", hostData);
        QCOMPARE(host->ControlDomainZero()->OpaqueRef(), QString("OpaqueRef:dom0"));
        QCOMPARE(host->OtherControlDomains().first()->OpaqueRef(), QString("OpaqueRef:driver"));
    }

    void groupAdaptersReleaseChildrenWithTheirRoot()
    {
        class CountingAdapter : public IAcceptGroups
        {
            public:
                CountingAdapter(int& live, int& destroyed) : m_live(live), m_destroyed(destroyed)
                {
                    ++this->m_live;
                }

                ~CountingAdapter() override
                {
                    --this->m_live;
                    ++this->m_destroyed;
                }

                IAcceptGroups* Add(Grouping*, const QVariant& group, const QString&, const QVariantMap&, int, XenConnection*) override
                {
                    if (!group.isValid())
                        return this;
                    return this->createChildAdapter<CountingAdapter>(this->m_live, this->m_destroyed);
                }

                void FinishedInThisGroup(bool) override {}

            private:
                int& m_live;
                int& m_destroyed;
        };

        int live = 0;
        int destroyed = 0;
        for (int refresh = 0; refresh < 32; ++refresh)
        {
            {
                CountingAdapter root(live, destroyed);
                // Add() may return the same adapter; that pointer is borrowed.
                QCOMPARE(root.Add(nullptr, QVariant(), QString(), QVariantMap(), 0, nullptr), static_cast<IAcceptGroups*>(&root));
                for (int i = 0; i < 50; ++i)
                {
                    IAcceptGroups* child = root.Add(nullptr, true, QString(), QVariantMap(), 0, nullptr);
                    for (int j = 0; j < 3; ++j)
                    {
                        IAcceptGroups* leaf = child->Add(nullptr, true, QString(), QVariantMap(), 1, nullptr);
                        leaf->FinishedInThisGroup(false);
                    }
                    child->FinishedInThisGroup(true);
                }
                QCOMPARE(live, 201);
            }
            QCOMPARE(live, 0);
            QCOMPARE(destroyed, (refresh + 1) * 201);
        }

        // A failed population must reclaim its children during stack unwinding.
        try
        {
            auto root = std::make_unique<CountingAdapter>(live, destroyed);
            root->Add(nullptr, true, QString(), QVariantMap(), 0, nullptr);
            throw 1;
        } catch (int)
        {
        }
        QCOMPARE(live, 0);
        QCOMPARE(destroyed, 32 * 201 + 2);
    }

    void groupingTagIsFreedWithTheLastReference()
    {
        TagsGrouping grouping(nullptr);
        QVariant itemData = GroupingTag::ToVariant(new GroupingTag(&grouping, QVariant(), QVariant("Tags")));
        QWeakPointer<GroupingTag> watch = itemData.value<QSharedPointer<GroupingTag>>();
        QVERIFY(GroupingTag::FromVariant(itemData));
        QCOMPARE(GroupingTag::FromVariant(itemData)->getGroup().toString(), QString("Tags"));
        QVERIFY(!GroupingTag::FromVariant(QVariant("not a tag")));

        // A copy (e.g. saved expansion state) keeps it alive after the tree item goes
        QVariant saved = itemData;
        itemData = QVariant();
        QVERIFY(!watch.isNull());
        saved = QVariant();
        QVERIFY(watch.isNull());
    }

    void customFieldDefinitionsAndValuesMatchCSharp()
    {
        // C# GetCustomFieldDefinitionXML, as XenCenter stores it in gui_config
        const QList<CustomFieldDefinition> definitions{
            CustomFieldDefinition("Owner", CustomFieldDefinition::Type::String),
            CustomFieldDefinition("Expires", CustomFieldDefinition::Type::Date)};
        const QString xml = CustomFieldsManager::DefinitionsToXml(definitions);
        QCOMPARE(xml, QString("<CustomFieldDefinitions>"
                              "<CustomFieldDefinition name=\"Owner\" type=\"String\" defaultValue=\"\"/>"
                              "<CustomFieldDefinition name=\"Expires\" type=\"Date\" defaultValue=\"\"/>"
                              "</CustomFieldDefinitions>"));
        const QList<CustomFieldDefinition> parsed = CustomFieldsManager::DefinitionsFromXml(xml);
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed.at(1).GetName(), QString("Expires"));
        QVERIFY(parsed.at(1).GetType() == CustomFieldDefinition::Type::Date);

        // Values: dates are stored in UTC with C#'s "u" format
        const CustomFieldDefinition expires = definitions.at(1);
        const QDateTime when(QDate(2026, 3, 4), QTime(5, 6, 7), Qt::UTC);
        QCOMPARE(CustomFieldsManager::ValueToInvariantString(expires.GetType(), when), QString("2026-03-04 05:06:07Z"));
        const QVariantMap otherConfig{{"XenCenter.CustomFields.Expires", "2026-03-04 05:06:07Z"},
                                      {"XenCenter.CustomFields.Owner", ""}};
        QCOMPARE(CustomFieldsManager::GetCustomFieldValue(otherConfig, expires).toDateTime(), when);
        QVERIFY(CustomFieldsManager::GetCustomFieldValue(otherConfig, definitions.at(0)).isNull());
        QVERIFY(CustomFieldsManager::ParseValue(CustomFieldDefinition::Type::Date, "not a date").isNull());
        QVERIFY(CustomFieldsManager::ValueToInvariantString(CustomFieldDefinition::Type::String, QVariant()).isEmpty());
    }

    void filteredSearchDoesNotShareBaseFilter()
    {
        // The navigation tree keeps saved and organization searches and deletes the copy made for
        // the search box; that copy must not own (and so free) the base search's filter
        QueryFilter* baseFilter = new BoolQuery(XenSearch::PropertyNames::in_any_appliance, true);
        Search base(new Query(new QueryScope(XenSearch::ObjectTypes::AllIncFolders), baseFilter), new VAppGrouping(nullptr), "", "", false);

        Search* filtered = base.AddFullTextFilter("web");
        QVERIFY(filtered != &base);
        QCOMPARE(filtered->GetGrouping(), base.GetGrouping()); // shared, not owned by the copy
        GroupQuery* combined = dynamic_cast<GroupQuery*>(filtered->GetQuery()->getQueryFilter());
        QVERIFY(combined);
        QCOMPARE(combined->getSubQueries().size(), 2);
        QVERIFY(combined->getSubQueries().at(0) != baseFilter);
        QVERIFY(combined->getSubQueries().at(0)->Equals(baseFilter));
        delete filtered;

        QCOMPARE(base.GetQuery()->getQueryFilter(), baseFilter);
        QVERIFY(base.GetGrouping());
    }

    void searchOfAServerOrPoolMatchesItsObjects()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"uuid", "pool-uuid"}, {"name_label", "pool"}, {"master", "OpaqueRef:h1"}});
        for (const QString& n : {QString("1"), QString("2")})
        {
            cache->Update(XenObjectType::Host, "OpaqueRef:h" + n, QVariantMap{{"uuid", "host-uuid-" + n}, {"name_label", "host"}});
            cache->Update(XenObjectType::VM, "OpaqueRef:vm" + n, QVariantMap{{"uuid", "vm-uuid-" + n}, {"name_label", "vm"},
                                                                              {"power_state", "Running"}, {"resident_on", "OpaqueRef:h" + n}});
        }
        const auto matches = [&](const QString& type, const QString& ref, const QString& vmRef)
        {
            std::unique_ptr<Search> search(Search::SearchFor({ref}, {type}, &connection));
            return search->GetQuery()->match(cache->ResolveObjectData(XenObjectType::VM, vmRef), "vm", &connection);
        };
        QVERIFY(matches("host", "OpaqueRef:h1", "OpaqueRef:vm1"));
        QVERIFY(!matches("host", "OpaqueRef:h1", "OpaqueRef:vm2"));
        QVERIFY(matches("pool", "OpaqueRef:p", "OpaqueRef:vm1"));
        QVERIFY(matches("pool", "OpaqueRef:p", "OpaqueRef:vm2"));

        // Disks are on the server that has their storage
        cache->Update(XenObjectType::PBD, "OpaqueRef:pbd", QVariantMap{{"host", "OpaqueRef:h1"}, {"SR", "OpaqueRef:sr"}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"uuid", "sr"}, {"shared", false}, {"PBDs", QVariantList{"OpaqueRef:pbd"}}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi", QVariantMap{{"uuid", "vdi"}, {"SR", "OpaqueRef:sr"}});
        const auto hasDisk = [&](const QString& ref)
        {
            std::unique_ptr<Search> search(Search::SearchFor({ref}, {"host"}, &connection, new QueryScope(XenSearch::ObjectTypes::AllIncFolders)));
            return search->GetQuery()->match(cache->ResolveObjectData(XenObjectType::VDI, "OpaqueRef:vdi"), "vdi", &connection);
        };
        QVERIFY(hasDisk("OpaqueRef:h1"));
        QVERIFY(!hasDisk("OpaqueRef:h2"));
    }

    void theSamePoolIsConnectedOnce()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection first, second;
        const auto connect = [port](XenConnection& connection, const QString& hostname)
        {
            connection.SetHostname(hostname);
            connection.SetPort(port);
            connection.SetUsername("root");
            connection.SetPassword("test");
            QSignalSpy results(&connection, &XenConnection::ConnectionResult);
            connection.BeginConnect(false);
            for (int i = 0; i < 200 && results.isEmpty(); ++i)
                QTest::qWait(50);
            return results.isEmpty() ? QString("no result") : results.first().at(0).toBool() ? QString("connected") : results.first().at(1).toString();
        };
        Xen::ConnectionsManager::instance()->AddConnection(&first);
        Xen::ConnectionsManager::instance()->AddConnection(&second);
        const auto end = qScopeGuard([&]()
        {
            for (XenConnection* connection : {&first, &second})
            {
                connection->EndConnect();
                Xen::ConnectionsManager::instance()->RemoveConnection(connection);
            }
        });

        QCOMPARE(connect(first, "127.0.0.1"), QString("connected"));
        QCOMPARE(connect(second, "127.1"), QString("You are already connected to 'pool'."));
        QVERIFY(!second.IsConnected());
        QVERIFY(first.IsConnected());

        // Not if the other one was disconnected, and the same connection can connect again
        first.EndConnect();
        QCOMPARE(connect(second, "127.1"), QString("connected"));
        second.EndConnect();
        QCOMPARE(connect(second, "127.1"), QString("connected"));
    }

    void onlyTheSearchedNetworksAreGroups()
    {
        class GroupCollector : public IAcceptGroups
        {
            public:
                QStringList Names; //!< Groups, then their members

                IAcceptGroups* Add(Grouping*, const QVariant&, const QString&, const QVariantMap& data, int, XenConnection*) override
                {
                    this->Names.append(data.value("name_label").toString());
                    return this;
                }

                void FinishedInThisGroup(bool) override {}
        };

        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        const auto end = qScopeGuard([&connection]() { connection.EndConnect(); });

        XenCache* cache = connection.GetCache();
        for (const QString& n : {QString("1"), QString("2")})
        {
            cache->Update(XenObjectType::Network, "OpaqueRef:n" + n, QVariantMap{{"uuid", "n" + n}, {"name_label", "net" + n}, {"VIFs", QVariantList{"OpaqueRef:f" + n}}});
            cache->Update(XenObjectType::VIF, "OpaqueRef:f" + n, QVariantMap{{"VM", "OpaqueRef:vm"}, {"network", "OpaqueRef:n" + n}});
        }
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm"}, {"name_label", "vm"}, {"power_state", "Running"},
                                                                       {"VIFs", QVariantList{"OpaqueRef:f1", "OpaqueRef:f2"}}});

        const auto shown = [&](GroupQuery::GroupQueryType type, const QStringList& networks)
        {
            QList<QueryFilter*> conditions{new StringPropertyQuery(XenSearch::PropertyNames::label, "vm", StringPropertyQuery::MatchType::ExactMatch)};
            for (const QString& network : networks)
                conditions.append(new RecursiveXMOListPropertyQuery(XenSearch::PropertyNames::networks,
                    new StringPropertyQuery(XenSearch::PropertyNames::uuid, network, StringPropertyQuery::MatchType::ExactMatch)));
            Search search(new Query(new QueryScope(XenSearch::ObjectTypes::VM), new GroupQuery(type, conditions)),
                          new XenModelObjectPropertyGrouping(XenSearch::PropertyNames::networks), "", "", false);
            GroupCollector found;
            search.PopulateAdapters(&connection, {&found});
            return found.Names;
        };
        using Type = GroupQuery::GroupQueryType;
        QCOMPARE(shown(Type::And, {}), QStringList({"net1", "vm", "net2", "vm"}));
        QCOMPARE(shown(Type::And, {"n1"}), QStringList({"net1", "vm"}));
        QCOMPARE(shown(Type::Or, {"n1", "n2"}), QStringList({"net1", "vm", "net2", "vm"}));

        // The older kind of the condition
        Search search(new Query(new QueryScope(XenSearch::ObjectTypes::VM), new XenModelObjectListContainsQuery(XenSearch::PropertyNames::networks, "n2", true)),
                      new XenModelObjectPropertyGrouping(XenSearch::PropertyNames::networks), "", "", false);
        GroupCollector found;
        search.PopulateAdapters(&connection, {&found});
        QCOMPARE(found.Names, QStringList({"net2", "vm"}));
    }

    void customFieldsAreGroupedByFieldAndValue()
    {
        class GroupCollector : public IAcceptGroups
        {
            public:
                QStringList Names;
                int Depth = 0;

                IAcceptGroups* Add(Grouping* grouping, const QVariant& group, const QString&, const QVariantMap& data, int, XenConnection*) override
                {
                    ++this->Depth;
                    if (!grouping)
                    {
                        this->Names.append(data.value("name_label").toString());
                        return this;
                    }
                    this->Names.append(QString(this->Depth, '>') + grouping->getGroupName(group));
                    return this;
                }

                void FinishedInThisGroup(bool) override { --this->Depth; }
        };

        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        const auto end = qScopeGuard([&connection]() { connection.EndConnect(); });

        XenCache* cache = connection.GetCache();
        const auto vm = [cache](const QString& name, const QVariantMap& fields)
        {
            cache->Update(XenObjectType::VM, "OpaqueRef:" + name, QVariantMap{{"uuid", name}, {"name_label", name}, {"power_state", "Halted"}, {"other_config", fields}});
        };
        vm("vm1", {{"XenCenter.CustomFields.dept", "IT"}, {"XenCenter.CustomFields.owner", "alice"}});
        vm("vm2", {{"XenCenter.CustomFields.owner", "bob"}});
        vm("vm3", {{"XenCenter.CustomFields.owner", "alice"}});

        Search search(new Query(new QueryScope(XenSearch::ObjectTypes::VM), new StringPropertyQuery(XenSearch::PropertyNames::label, "vm", StringPropertyQuery::MatchType::StartsWith)),
                      new AllCustomFieldsGrouping(), "test");
        GroupCollector found;
        search.PopulateAdapters(&connection, {&found});
        found.Names.removeAll(QString());
        QCOMPARE(found.Names, QStringList({">dept", ">>IT", "vm1", ">owner", ">>alice", "vm1", "vm3", ">>bob", "vm2"}));

        // A date is shown as on the General tab
        const CustomFieldGrouping byDate(CustomFieldDefinition("expires", CustomFieldDefinition::Type::Date));
        QVERIFY(byDate.getGroupName("2026-03-15 10:30:00Z") != QString("2026-03-15 10:30:00Z"));
        QCOMPARE(byDate.getGroupName("none"), QString("none"));
    }

    void theTransportEndsWithTheConnection()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        pool.api.setKeepAlive();
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);

        XenAPI::Session* session = connection.GetSession();
        QVERIFY(session);
        XenConnection* transport = session->GetConnection();
        QVERIFY(transport && transport->IsTransportConnected());
        connection.EndConnect();
        QTRY_VERIFY_WITH_TIMEOUT(!transport->IsTransportConnected(), 5000);
        QVERIFY_EXCEPTION_THROWN(session->SendApiRequest("{}"), std::runtime_error); // Whoever still has it gets an error at once
    }

    void objectsAreLockedWhileAnActionUsesThem()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        QSignalSpy changes(cache, &XenCache::objectChanged);
        for (XenObjectType type : {XenObjectType::VM, XenObjectType::SR, XenObjectType::VDI})
        {
            cache->Update(type, "OpaqueRef:x", QVariantMap{{"uuid", "x"}});
            const QSharedPointer<XenObject> object = cache->ResolveObject(type, "OpaqueRef:x");
            QVERIFY(!object->IsLocked());
            changes.clear();
            {
                const XenObjectLock first({object, QSharedPointer<XenObject>()});
                QVERIFY(object->IsLocked());
                {
                    const XenObjectLock second({object});
                }
                QVERIFY(object->IsLocked()); // The first one still uses it
                QCoreApplication::processEvents();
                QCOMPARE(changes.count(), 1); // Buttons follow
            }
            QVERIFY(!object->IsLocked());
            QCoreApplication::processEvents();
            QCOMPARE(changes.count(), 2);
        }
    }

    void onlyVmsOfVappsAreInTheVappsView()
    {
        class GroupCollector : public IAcceptGroups
        {
            public:
                QStringList Names; //!< Groups with a colon, then their members
                QList<XenObjectType> Types;

                IAcceptGroups* Add(Grouping* grouping, const QVariant& group, const QString& objectType, const QVariantMap& data, int, XenConnection*) override
                {
                    this->Types.append(XenObject::TypeFromString(objectType));
                    this->Names.append(grouping ? grouping->getGroupName(group) + ":" : data.value("name_label").toString());
                    return this;
                }

                void FinishedInThisGroup(bool) override {}
        };

        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        const auto end = qScopeGuard([&connection]() { connection.EndConnect(); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VMAppliance, "OpaqueRef:full", QVariantMap{{"uuid", "full"}, {"name_label", "Full"}, {"VMs", QVariantList{"OpaqueRef:in"}}});
        cache->Update(XenObjectType::VMAppliance, "OpaqueRef:empty", QVariantMap{{"uuid", "empty"}, {"name_label", "Empty"}, {"VMs", QVariantList()}});
        cache->Update(XenObjectType::VM, "OpaqueRef:in", QVariantMap{{"uuid", "in"}, {"name_label", "in"}, {"power_state", "Halted"}, {"appliance", "OpaqueRef:full"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:out", QVariantMap{{"uuid", "out"}, {"name_label", "out"}, {"power_state", "Halted"}, {"appliance", "OpaqueRef:NULL"}});

        Search search(new Query(new QueryScope(XenSearch::ObjectTypes::AllIncFolders | XenSearch::ObjectTypes::Appliance), new BoolQuery(XenSearch::PropertyNames::in_any_appliance, true)),
                      new VAppGrouping(nullptr), "test");
        GroupCollector found;
        search.PopulateAdapters(&connection, {&found});
        QCOMPARE(found.Names, QStringList({"Empty:", "Full:", "in"}));
        QCOMPARE(found.Types, QList<XenObjectType>({XenObjectType::VMAppliance, XenObjectType::VMAppliance, XenObjectType::VM})); // Commands need the vApp itself
        QVERIFY(!XenSearch::PropertyAccessors::Get(XenSearch::PropertyNames::appliance)(cache->ResolveObject(XenObjectType::VM, "OpaqueRef:out").data()).isValid());
    }

    void sharedIsoLibrariesAreRemoteStorage()
    {
        using XenSearch::ObjectTypes;
        XenConnection connection;
        const auto typeOf = [&connection](const QString& type, bool shared)
        {
            const QVariantMap sr{{"uuid", "sr"}, {"type", type}, {"shared", shared}, {"ref", "OpaqueRef:sr"}};
            connection.GetCache()->Update(XenObjectType::SR, "OpaqueRef:sr", sr);
            const bool local = QueryScope(ObjectTypes::LocalSR).wantType(sr, "sr", &connection);
            // Both ways to ask for it must agree
            const QVariant property = XenSearch::PropertyAccessors::Get(XenSearch::PropertyNames::type)(connection.GetCache()->ResolveObject(XenObjectType::SR, "OpaqueRef:sr").data());
            return local == (property.value<ObjectTypes>() == ObjectTypes::LocalSR) ? QString(local ? "local" : "remote") : QString("differs");
        };
        for (const QString& type : {QString("lvm"), QString("ext"), QString("udev"), QString("xfs")})
            QCOMPARE(typeOf(type, false), QString("local"));
        QCOMPARE(typeOf("iso", true), QString("remote"));
        QCOMPARE(typeOf("iso", false), QString("remote"));
        QCOMPARE(typeOf("nfs", true), QString("remote"));
        QCOMPARE(typeOf("lvmoiscsi", true), QString("remote"));
    }

    void addressConditionsCompareWholeAddresses()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:gm", QVariantMap{{"networks", QVariantMap{{"0/ip", "10.0.0.10"}, {"0/ipv6/0", "fe80::1"}}}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif", QVariantMap{{"uuid", "vif"}, {"device", "0"}, {"VM", "OpaqueRef:vm"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm"}, {"name_label", "vm"}, {"power_state", "Running"},
                                                                    {"guest_metrics", "OpaqueRef:gm"}, {"VIFs", QVariantList{"OpaqueRef:vif"}}});
        const auto matches = [&](const QString& address)
        {
            return IPAddressQuery(XenSearch::PropertyNames::ip_address, address).Match(cache->ResolveObjectData(XenObjectType::VM, "OpaqueRef:vm"), "vm", &connection).toBool();
        };
        QVERIFY(matches("10.0.0.10"));
        QVERIFY(!matches("10.0.0.1"));
        QVERIFY(matches("10.0.0.*"));
        QVERIFY(matches("10.x.0.10"));
        QVERIFY(!matches("10.0.1.*"));
        QVERIFY(matches("fe80:0::1"));
        QVERIFY(!matches("fe80::10"));
        QVERIFY(!matches(""));
    }

    void clusterNetworkMayUseItsOwnNic()
    {
        XenConnection pool, server;
        pool.GetCache()->Update(XenObjectType::PIF, "OpaqueRef:cp", QVariantMap{{"uuid", "cp"}, {"device", "eth1"}, {"VLAN", -1}});
        pool.GetCache()->Update(XenObjectType::ClusterHost, "OpaqueRef:ch", QVariantMap{{"uuid", "ch"}, {"PIF", "OpaqueRef:cp"}});

        XenCache* cache = server.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"uuid", "h"}, {"PIFs", QVariantList{"OpaqueRef:p0", "OpaqueRef:p1"}}});
        cache->Update(XenObjectType::Network, "OpaqueRef:n", QVariantMap{{"uuid", "n"}, {"name_label", "n"}});
        const auto pif = [cache](const QString& ref, const QString& device, bool management, const QString& mode)
        {
            cache->Update(XenObjectType::PIF, ref, QVariantMap{{"uuid", ref}, {"device", device}, {"VLAN", -1}, {"management", management}, {"ip_configuration_mode", mode},
                                                               {"network", "OpaqueRef:n"}, {"host", "OpaqueRef:h"}});
        };
        const QSharedPointer<Host> host = cache->ResolveObject<Host>(XenObjectType::Host, "OpaqueRef:h");
        bool inBond = true;
        pif("OpaqueRef:p0", "eth0", true, "DHCP");
        pif("OpaqueRef:p1", "eth1", false, "None");
        QVERIFY(!PoolJoinRules::HasIpForClusterNetwork(&pool, host, &inBond));
        QVERIFY(!inBond);
        pif("OpaqueRef:p1", "eth1", false, "Static");
        QVERIFY(PoolJoinRules::HasIpForClusterNetwork(&pool, host, &inBond));
        pif("OpaqueRef:p1", "eth1", true, "Static");
        QVERIFY(PoolJoinRules::HasIpForClusterNetwork(&pool, host, &inBond));
    }

    void failedPathsAreNoticedIfTheDriverSupportsMultipathing()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const auto update = [cache](const QVariantMap& smConfig, const QVariantMap& features, const QString& multipathed, const QString& paths)
        {
            cache->Update(XenObjectType::SM, "OpaqueRef:sm", QVariantMap{{"uuid", "sm"}, {"type", "lvmohba"}, {"features", features}});
            cache->Update(XenObjectType::PBD, "OpaqueRef:pbd", QVariantMap{{"uuid", "pbd"}, {"SR", "OpaqueRef:sr"}, {"currently_attached", true},
                                                                            {"other_config", QVariantMap{{"multipathed", multipathed}, {"mpath-3600", paths}}}});
            cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"uuid", "sr"}, {"type", "lvmohba"}, {"sm_config", smConfig}, {"PBDs", QVariantList{"OpaqueRef:pbd"}}});
            return cache->ResolveObject<SR>(XenObjectType::SR, "OpaqueRef:sr");
        };
        const QVariantMap none, inConfig{{"multipathable", "true"}}, inDriver{{"SR_MULTIPATH", 1}};
        QVERIFY(!update(none, none, "true", "[1, 2]")->MultipathCapable());
        QVERIFY(update(none, none, "true", "[1, 2]")->MultipathAOK());
        QVERIFY(update(inConfig, none, "true", "[1, 2]")->MultipathCapable());
        QVERIFY(!update(inConfig, none, "true", "[1, 2]")->MultipathAOK());
        QVERIFY(update(none, inDriver, "true", "[1, 2]")->MultipathCapable());
        QVERIFY(!update(none, inDriver, "true", "[1, 2]")->MultipathAOK());
        QVERIFY(update(none, inDriver, "true", "[2, 2]")->MultipathAOK());
        QVERIFY(update(none, inDriver, "false", "[1, 2]")->MultipathAOK());
    }

    void searchForAGroupOwnsItsGrouping()
    {
        using XenSearch::PropertyNames;
        // The search page deletes the search of the group that was clicked, while the tree keeps the groupings
        const QList<Grouping*> inner{new HostGrouping(new PoolGrouping()), new TypeGrouping(), new TagsGrouping(), new VAppGrouping(), new FolderGrouping(),
                                     new PropertyGrouping(PropertyNames::os_name), new BoolGrouping(PropertyNames::read_caching_enabled),
                                     new XenModelObjectPropertyGrouping(PropertyNames::networks), new AllCustomFieldsGrouping(),
                                     new CustomFieldGrouping(CustomFieldDefinition("field", CustomFieldDefinition::Type::Date))};
        for (Grouping* grouping : inner)
        {
            PropertyGrouping outer(PropertyNames::power_state, grouping);
            for (auto create : {&Search::SearchForNonVappGroup, &Search::SearchForFolderGroup, &Search::SearchForVappGroup})
            {
                std::unique_ptr<Search> search(create(&outer, QVariant(), QVariant("Running")));
                QVERIFY(search->GetGrouping());
                QVERIFY(search->GetGrouping() != grouping);
                QVERIFY(search->GetGrouping()->equals(grouping));
                QCOMPARE(!search->GetGrouping()->subgrouping(), !grouping->subgrouping());
            }
            QCOMPARE(outer.subgrouping(), grouping);
            QVERIFY(!grouping->getGroupingName().isEmpty());
        }
        qDeleteAll(inner);

        PropertyGrouping single(PropertyNames::power_state);
        std::unique_ptr<Search> search(Search::SearchForNonVappGroup(&single, QVariant(), QVariant("Running")));
        QVERIFY(!search->GetGrouping());
    }

    void searchManagerListsBuiltInAndPoolSearches()
    {
        SearchManager* manager = SearchManager::instance();
        QSignalSpy changed(manager, &SearchManager::SearchesChanged);

        // C#'s seven built-in searches
        int builtIn = 0;
        for (const SearchManager::Entry& entry : manager->GetSearches())
            builtIn += entry.isDefault ? 1 : 0;
        QCOMPARE(builtIn, 7);
        std::unique_ptr<Search> byOs(manager->CreateSearch("dead-beef-1234-vmsbyos"));
        QVERIFY(byOs);
        QVERIFY(byOs->IsDefaultSearch());
        QVERIFY(dynamic_cast<PropertyGrouping*>(byOs->GetGrouping()));

        // A search saved on a pool appears once its connection is known
        const QString xml = "<Search uuid=\"abc\" name=\"Mine\" major_version=\"2\" minor_version=\"0\">"
                            "<Query><QueryScope><VM /></QueryScope></Query><sorting /></Search>";
        XenConnection* connection = new XenConnection(nullptr);
        connection->GetCache()->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{
            {"name_label", "pool"}, {"gui_config", QVariantMap{{SearchManager::GuiConfigKey("abc"), xml}}}});
        Xen::ConnectionsManager::instance()->AddConnection(connection);
        QTRY_VERIFY(manager->Contains("abc"));
        QVERIFY(changed.count() >= 1);
        QCOMPARE(manager->ConnectionsHolding("abc"), QList<XenConnection*>({connection}));
        std::unique_ptr<Search> mine(manager->CreateSearch("abc"));
        QVERIFY(mine);
        QCOMPARE(mine->GetName(), QString("Mine"));
        QCOMPARE(mine->GetConnection(), connection);
        QVERIFY(!mine->IsDefaultSearch());

        // ... and goes when the pool no longer has it
        connection->GetCache()->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{
            {"name_label", "pool"}, {"gui_config", QVariantMap()}});
        QTRY_VERIFY(!manager->Contains("abc"));

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
    }

    void savedSearchesReadAndWriteXenCenterXml()
    {
        // As C# SearchToXML stores it in a pool's gui_config ("xensearch.Search-<uuid>")
        const QString xml =
            "<Search uuid=\"1234\" name=\"Running web VMs\" major_version=\"2\" minor_version=\"0\">"
            "<Query><QueryScope><VM /><Snapshot /></QueryScope>"
            "<GroupQuery type=\"And\">"
            "<EnumPropertyQuery property=\"power_state\" equals=\"yes\" query=\"Running\" />"
            "<EnumPropertyQuery property=\"virtualisation_status\" equals=\"no\" query=\"IoDriversInstalled, ManagementInstalled\" />"
            "<StringPropertyQuery property=\"label\" casesensitive=\"no\" query=\"web\" type=\"startswith\" />"
            "<RecursiveXMOPropertyQuery property=\"pool\"><StringPropertyQuery property=\"uuid\" casesensitive=\"no\" query=\"pool-uuid\" type=\"exactmatch\" /></RecursiveXMOPropertyQuery>"
            "<DatePropertyQuery property=\"start_time\" query=\"20260301\" type=\"lastweek\" />"
            "<IntPropertyQuery property=\"memory\" query=\"1073741824\" type=\"gt\" />"
            "<BooleanQuery property=\"read_caching_enabled\" query=\"yes\" />"
            "<StringListContainsQuery property=\"tags\" contains=\"yes\" query=\"production\" />"
            "<CustomFieldQuery query=\"alice\" type=\"exactmatch\"><CustomFieldDefinition name=\"owner\" type=\"String\" defaultValue=\"\" /></CustomFieldQuery>"
            "</GroupQuery></Query>"
            "<XenModelObjectPropertyGrouping property=\"pool\"><PropertyGrouping property=\"os_name\" /></XenModelObjectPropertyGrouping>"
            "<columns><column name=\"name\" width=\"200\" /><column name=\"state\" width=\"10\" /></columns>"
            "<sorting><sort column=\"name\" ascending=\"yes\" /></sorting>"
            "</Search>";

        std::unique_ptr<Search> search(SearchMarshalling::LoadSearch(xml));
        QVERIFY(search);
        QCOMPARE(search->GetName(), QString("Running web VMs"));
        QCOMPARE(search->GetUUID(), QString("1234"));
        QCOMPARE(search->GetQuery()->getQueryScope()->getObjectTypes(),
                 XenSearch::ObjectTypes::VM | XenSearch::ObjectTypes::Snapshot);
        auto* group = dynamic_cast<GroupQuery*>(search->GetQuery()->getQueryFilter());
        QVERIFY(group);
        QCOMPARE(group->getSubQueries().size(), 9);
        auto* tools = dynamic_cast<EnumQuery*>(group->getSubQueries().at(1));
        QVERIFY(tools && tools->isNegated());
        QCOMPARE(tools->getValue(), QString("IoDriversInstalled, ManagementInstalled"));
        QVERIFY(dynamic_cast<RecursiveXMOPropertyQuery*>(group->getSubQueries().at(3)));
        auto* date = dynamic_cast<DateQuery*>(group->getSubQueries().at(4));
        QVERIFY(date);
        QCOMPARE(date->getComparisonType(), DateQuery::ComparisonType::LastWeek);
        QVERIFY(dynamic_cast<TagQuery*>(group->getSubQueries().at(7)));
        auto* owner = dynamic_cast<CustomFieldQuery*>(group->getSubQueries().at(8));
        QVERIFY(owner);
        QCOMPARE(owner->getFieldName(), QString("owner"));
        QVERIFY(dynamic_cast<PoolGrouping*>(search->GetGrouping()));
        auto* byOs = dynamic_cast<PropertyGrouping*>(search->GetGrouping()->subgrouping());
        QVERIFY(byOs);
        QCOMPARE(byOs->property(), XenSearch::PropertyNames::os_name);
        QCOMPARE(search->GetColumns().size(), 1); // the obsolete "state" column is dropped (CA-25116)
        QCOMPARE(search->GetSorting().size(), 1);

        // Writing and reading again gives the same search
        const QString written = SearchMarshalling::SearchToXml(search.get());
        QVERIFY(written.startsWith("<Search "));
        QVERIFY(written.contains("type=\"lastweek\""));
        QVERIFY(written.contains("<XenModelObjectPropertyGrouping property=\"pool\">"));
        std::unique_ptr<Search> again(SearchMarshalling::LoadSearch(written));
        QVERIFY(again);
        QVERIFY(again->GetQuery()->getQueryFilter()->Equals(search->GetQuery()->getQueryFilter()));
        QCOMPARE(SearchMarshalling::SearchToXml(again.get()), written);

        // A file as C# SearchesToXML writes it (namespace, doctype); placeholders are not saved
        std::unique_ptr<Search> withPlaceholder(new Search(new Query(new QueryScope(XenSearch::ObjectTypes::Server),
            new GroupQuery(GroupQuery::GroupQueryType::Or, {new DummyQuery(),
                new StringPropertyQuery(XenSearch::PropertyNames::label, "x", StringPropertyQuery::MatchType::Contains)})),
            nullptr, "servers", "5678"));
        const QString file = SearchMarshalling::SearchesToXml({search.get(), withPlaceholder.get()});
        QVERIFY(file.startsWith("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE xensearch"));
        QVERIFY(file.contains("xmlns=\"http://www.citrix.com/XenCenter/XenSearch/schema\""));
        QVERIFY(!file.contains("DummyQuery"));
        bool ok = false;
        QList<Search*> loaded = SearchMarshalling::LoadSearches(file, &ok);
        QVERIFY(ok);
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(1)->GetName(), QString("servers"));
        qDeleteAll(loaded);

        // Unknown future versions are refused, as C# does
        QVERIFY(!SearchMarshalling::LoadSearch("<Search uuid=\"u\" name=\"n\" major_version=\"3\" minor_version=\"0\"><Query><QueryScope><VM/></QueryScope></Query></Search>"));
        QVERIFY(!SearchMarshalling::LoadSearch("null"));
    }

    void conditionsReadTypedPropertiesLikeCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const QDateTime started = QDateTime::currentDateTimeUtc().addDays(-1);
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:gm", QVariantMap{
            {"os_version", QVariantMap{{"name", "Debian 12"}}}});
        cache->Update(XenObjectType::VMMetrics, "OpaqueRef:m", QVariantMap{{"start_time", started.toString("yyyyMMdd'T'HH:mm:ss'Z'")}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "web"},
            {"power_state", "Running"}, {"guest_metrics", "OpaqueRef:gm"}, {"metrics", "OpaqueRef:m"}});
        const QVariantMap vm = cache->ResolveObjectData(XenObjectType::VM, "OpaqueRef:vm");
        auto match = [&](const QueryFilter& q) { return q.Match(vm, "vm", &connection); };

        // Enum conditions carry the C# names
        QCOMPARE(match(EnumQuery(XenSearch::PropertyNames::power_state, "Running")).toBool(), true);
        QCOMPARE(match(EnumQuery(XenSearch::PropertyNames::power_state, "Halted")).toBool(), false);
        QCOMPARE(XenSearch::PropertyAccessors::EnumName(XenSearch::PropertyNames::virtualisation_status, 12),
                 QString("IoDriversInstalled, ManagementInstalled"));
        QCOMPARE(XenSearch::PropertyAccessors::EnumName(XenSearch::PropertyNames::ha_restart_priority, "best-effort"),
                 QString("BestEffort"));

        // Values that live on related records (guest metrics, metrics)
        QCOMPARE(match(ValuePropertyQuery(XenSearch::PropertyNames::os_name, "Debian 12", true)).toBool(), true);
        QCOMPARE(match(DateQuery(XenSearch::PropertyNames::start_time, QDateTime(), DateQuery::ComparisonType::Yesterday)).toBool(), true);
        QCOMPARE(match(DateQuery(XenSearch::PropertyNames::start_time, QDateTime(), DateQuery::ComparisonType::Today)).toBool(), false);
        QCOMPARE(match(DateQuery(XenSearch::PropertyNames::start_time, QDateTime(), DateQuery::ComparisonType::ThisWeek)).toBool(), true);

        // C# MatchDate: before and after include the day itself
        const QDateTime noon(QDate(2026, 5, 4), QTime(12, 0));
        QVERIFY(DateQuery::MatchDate(noon, noon, DateQuery::ComparisonType::Before));
        QVERIFY(DateQuery::MatchDate(noon, noon, DateQuery::ComparisonType::After));
        QVERIFY(DateQuery::MatchDate(noon.addDays(-8), QDateTime(), DateQuery::ComparisonType::LastWeek, noon));
        QVERIFY(!DateQuery::MatchDate(noon.addDays(-8), QDateTime(), DateQuery::ComparisonType::ThisWeek, noon));
    }

    void genericGroupingsGroupLikeCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Network, "OpaqueRef:net", QVariantMap{{"uuid", "net-uuid"}, {"name_label", "LAN"}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif", QVariantMap{{"VM", "OpaqueRef:vm"}, {"network", "OpaqueRef:net"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "web"},
            {"power_state", "Running"}, {"VIFs", QVariantList{"OpaqueRef:vif"}},
            {"other_config", QVariantMap{{"XenCenter.CustomFields.owner", "alice"}}}});
        const QVariantMap vm = cache->ResolveObjectData(XenObjectType::VM, "OpaqueRef:vm");
        const QVariantMap network = cache->ResolveObjectData(XenObjectType::Network, "OpaqueRef:net");

        PropertyGrouping byPowerState(XenSearch::PropertyNames::power_state);
        byPowerState.SetConnection(&connection);
        QCOMPARE(byPowerState.getGroup(vm, "vm").toString(), QString("Running"));
        QCOMPARE(byPowerState.getGroupingName(), QString("Power State"));

        PropertyGrouping byTools(XenSearch::PropertyNames::virtualisation_status);
        QCOMPARE(byTools.getGroupName(1), QString("Unknown"));
        QCOMPARE(byTools.getGroupName(2), QString("Out of date"));
        QCOMPARE(byTools.getGroupName(12), QString("Fully optimized"));

        BoolGrouping byCaching(XenSearch::PropertyNames::read_caching_enabled);
        QCOMPARE(byCaching.getGroupName(true), QString("Read Caching Enabled"));
        QVERIFY(byCaching.getGroupName(false) != byCaching.getGroupName(true));

        XenModelObjectPropertyGrouping byNetwork(XenSearch::PropertyNames::networks);
        byNetwork.SetConnection(&connection);
        QCOMPARE(byNetwork.getGroup(vm, "vm").toList(), QVariantList({"OpaqueRef:net"}));
        QCOMPARE(byNetwork.getGroupName("OpaqueRef:net"), QString("LAN"));
        QVERIFY(byNetwork.belongsAsGroupNotMember(network, "network"));
        QVERIFY(!byNetwork.belongsAsGroupNotMember(vm, "vm"));
        std::unique_ptr<QueryFilter> onNetwork(byNetwork.getSubquery(QVariant(), "OpaqueRef:net"));
        QVERIFY(onNetwork);
        QCOMPARE(onNetwork->Match(vm, "vm", &connection).toBool(), true);

        CustomFieldGrouping byOwner(CustomFieldDefinition("owner", CustomFieldDefinition::Type::String));
        QCOMPARE(byOwner.getGroup(vm, "vm").toString(), QString("alice"));
        AllCustomFieldsGrouping byFields;
        QCOMPARE(byFields.getGroup(vm, "vm").toList(), QVariantList({"owner"}));

        XenModelObjectPropertyGrouping sameNetwork(XenSearch::PropertyNames::networks);
        QVERIFY(byNetwork.equals(&sameNetwork));
        QVERIFY(!byPowerState.equals(&byCaching));
    }

    void customFieldQueriesMatchXenCenterValues()
    {
        // XenCenter writes dates in UTC with DateTime.ToString("u")
        const QVariantMap vm{{"other_config", QVariantMap{
            {"XenCenter.CustomFields.owner", "Alice"},
            {"XenCenter.CustomFields.expires", "2026-03-15 10:30:00Z"},
            {"XenCenter.CustomFields.blank", ""}}}};

        CustomFieldQuery owner("owner", "ali", StringPropertyQuery::MatchType::StartsWith);
        QCOMPARE(owner.Match(vm, "vm", nullptr).toBool(), true);
        CustomFieldQuery other("owner", "bob", StringPropertyQuery::MatchType::Contains);
        QCOMPARE(other.Match(vm, "vm", nullptr).toBool(), false);
        // An empty value counts as no value, even for a "has this field" query
        CustomFieldQuery blank("blank", QString(), StringPropertyQuery::MatchType::Contains);
        QCOMPARE(blank.Match(vm, "vm", nullptr).toBool(), false);

        const QDateTime stored(QDate(2026, 3, 15), QTime(10, 30), Qt::UTC);
        CustomFieldDateQuery before("expires", stored.addDays(1), DateQuery::ComparisonType::Before);
        QCOMPARE(before.Match(vm, "vm", nullptr).toBool(), true);
        CustomFieldDateQuery after("expires", stored.addDays(1), DateQuery::ComparisonType::After);
        QCOMPARE(after.Match(vm, "vm", nullptr).toBool(), false);
        CustomFieldDateQuery sameDay("expires", stored.toLocalTime(), DateQuery::ComparisonType::Exact);
        QCOMPARE(sameDay.Match(vm, "vm", nullptr).toBool(), true);
    }

    void groupAndRecursiveQueriesMatchLikeCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"uuid", "pool-uuid"}, {"name_label", "pool"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "web01"},
            {"power_state", "Running"}});
        const QVariantMap vm = cache->ResolveObjectData(XenObjectType::VM, "OpaqueRef:vm");

        auto named = [](const QString& text) {
            return new StringPropertyQuery(XenSearch::PropertyNames::label, text, StringPropertyQuery::MatchType::Contains);
        };

        // An unfinished "Select a filter..." child must not decide a group (C# three-valued logic)
        GroupQuery andWithPlaceholder(GroupQuery::GroupQueryType::And, {named("web"), new DummyQuery()});
        QCOMPARE(andWithPlaceholder.Match(vm, "vm", &connection).toBool(), true);
        GroupQuery andFails(GroupQuery::GroupQueryType::And, {named("db"), new DummyQuery()});
        QCOMPARE(andFails.Match(vm, "vm", &connection).toBool(), false);
        GroupQuery onlyPlaceholder(GroupQuery::GroupQueryType::Or, {new DummyQuery()});
        QVERIFY(!onlyPlaceholder.Match(vm, "vm", &connection).isValid());
        GroupQuery nor(GroupQuery::GroupQueryType::Nor, {named("db"), new DummyQuery()});
        QCOMPARE(nor.Match(vm, "vm", &connection).toBool(), true);

        // "Pool is <pool>" as the editor builds it: a recursive query over the pool with a UUID subquery
        RecursiveXMOPropertyQuery inPool(XenSearch::PropertyNames::pool,
            new StringPropertyQuery(XenSearch::PropertyNames::uuid, "pool-uuid", StringPropertyQuery::MatchType::ExactMatch));
        QCOMPARE(inPool.Match(vm, "vm", &connection).toBool(), true);
        RecursiveXMOPropertyQuery otherPool(XenSearch::PropertyNames::pool,
            new StringPropertyQuery(XenSearch::PropertyNames::uuid, "other", StringPropertyQuery::MatchType::ExactMatch));
        QCOMPARE(otherPool.Match(vm, "vm", &connection).toBool(), false);

        // List relationships: a server's VMs, a VM's disks, storage and networks
        cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"uuid", "host-uuid"}, {"name_label", "xcp1"},
            {"resident_VMs", QVariantList{"OpaqueRef:vm"}}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"uuid", "sr-uuid"}, {"name_label", "nfs"}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi", QVariantMap{{"uuid", "vdi-uuid"}, {"name_label", "web-disk"},
            {"SR", "OpaqueRef:sr"}, {"VBDs", QVariantList{"OpaqueRef:vbd"}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:vbd", QVariantMap{{"VM", "OpaqueRef:vm"}, {"VDI", "OpaqueRef:vdi"}});
        cache->Update(XenObjectType::Network, "OpaqueRef:net", QVariantMap{{"uuid", "net-uuid"}, {"name_label", "lan"}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif", QVariantMap{{"VM", "OpaqueRef:vm"}, {"network", "OpaqueRef:net"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "web01"},
            {"power_state", "Running"}, {"resident_on", "OpaqueRef:h"},
            {"VBDs", QVariantList{"OpaqueRef:vbd"}}, {"VIFs", QVariantList{"OpaqueRef:vif"}}});
        const QVariantMap host = cache->ResolveObjectData(XenObjectType::Host, "OpaqueRef:h");
        const QVariantMap vmNow = cache->ResolveObjectData(XenObjectType::VM, "OpaqueRef:vm");

        RecursiveXMOListPropertyQuery hostHasWebVm(XenSearch::PropertyNames::vm, named("web"));
        QCOMPARE(hostHasWebVm.Match(host, "host", &connection).toBool(), true);
        RecursiveXMOListPropertyQuery hostHasDbVm(XenSearch::PropertyNames::vm, named("db"));
        QCOMPARE(hostHasDbVm.Match(host, "host", &connection).toBool(), false);

        RecursiveXMOListPropertyQuery vmDisk(XenSearch::PropertyNames::disks, named("web-disk"));
        QCOMPARE(vmDisk.Match(vmNow, "vm", &connection).toBool(), true);
        RecursiveXMOListPropertyQuery vmStorage(XenSearch::PropertyNames::storage, named("nfs"));
        QCOMPARE(vmStorage.Match(vmNow, "vm", &connection).toBool(), true);
        RecursiveXMOListPropertyQuery vmNetwork(XenSearch::PropertyNames::networks, named("lan"));
        QCOMPARE(vmNetwork.Match(vmNow, "vm", &connection).toBool(), true);

        // A nested "Select a filter..." keeps the result indeterminate instead of hiding everything
        RecursiveXMOListPropertyQuery unfinished(XenSearch::PropertyNames::vm, new DummyQuery());
        QVERIFY(!unfinished.Match(host, "host", &connection).isValid());

        // A related object that doesn't exist is no match, not an undecided one
        cache->Remove(XenObjectType::Pool, "OpaqueRef:p");
        QCOMPARE(inPool.Match(vmNow, "vm", &connection), QVariant(false));
        cache->Remove(XenObjectType::VM, "OpaqueRef:vm");
        QCOMPARE(hostHasWebVm.Match(host, "host", &connection), QVariant(false));
        ValuePropertyQuery noValue(XenSearch::PropertyNames::power_state, "Running", false);
        QCOMPARE(noValue.Match(host, "host", &connection), QVariant(false));
    }

    void anotherUsersTaskIsCancelledOnARealConnection()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection; // Unlike after ConnectToHost(), only its session's connection can send
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QVERIFY(connection.IsConnected());

        QSemaphore started, mayFinish;
        DelegatedAsyncOperation action(&connection, "Task", "", true, [&](DelegatedAsyncOperation* self)
        {
            self->SetRelatedTaskRef("OpaqueRef:task");
            self->SetCanCancel(true);
            started.release();
            mayFinish.tryAcquire(1, 10000);
            throw AsyncOperation::CancelledException();
        });
        action.SetElevatedLogin({"admin", "secret", "OpaqueRef:elevated-session"});
        action.RunAsync();
        QVERIFY(QTest::qWaitFor([&started]() { return started.tryAcquire(); }, 10000));
        action.Cancel();
        mayFinish.release();
        QTRY_COMPARE_WITH_TIMEOUT(int(action.GetState()), int(AsyncOperation::Cancelled), 10000);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QStringList cancelledBy;
        for (const QJsonObject& request : pool.api.recordedRequests())
        {
            if (request.value("method").toString() == "task.cancel")
                cancelledBy << request.value("params").toArray().first().toString();
        }
        QCOMPARE(cancelledBy, QStringList("OpaqueRef:elevated-session"));
        connection.EndConnect();
    }

    void searchWithUnfinishedConditionShowsEverything()
    {
        class NameCollector : public IAcceptGroups
        {
            public:
                QStringList Names;

                IAcceptGroups* Add(Grouping*, const QVariant&, const QString&, const QVariantMap& data, int, XenConnection*) override
                {
                    this->Names.append(data.value("name_label").toString());
                    return nullptr;
                }

                void FinishedInThisGroup(bool) override {}
        };

        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);

        const auto find = [&connection](QueryFilter* filter)
        {
            Search search(new Query(new QueryScope(XenSearch::ObjectTypes::Server), filter), nullptr, "test");
            NameCollector found;
            search.PopulateAdapters(&connection, {&found});
            found.Names.sort();
            return found.Names;
        };
        const auto named = [](const QString& name)
        {
            return new StringPropertyQuery(XenSearch::PropertyNames::label, name, StringPropertyQuery::MatchType::ExactMatch);
        };
        QCOMPARE(find(nullptr), QStringList({"one", "two"}));
        QCOMPARE(find(new DummyQuery()), QStringList({"one", "two"}));
        QCOMPARE(find(new GroupQuery(GroupQuery::GroupQueryType::And, {new DummyQuery()})), QStringList({"one", "two"}));
        QCOMPARE(find(new GroupQuery(GroupQuery::GroupQueryType::And, {new DummyQuery(), named("two")})), QStringList({"two"}));
        QCOMPARE(find(named("three")), QStringList());
        connection.EndConnect();
    }

    void standaloneServersAreNotShownInAPool()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"name_label", "h"}});
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"name_label", ""}, {"master", "OpaqueRef:h"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:v", QVariantMap{{"name_label", "v"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::SR, "OpaqueRef:s", QVariantMap{{"name_label", "s"}, {"shared", true}});
        PoolGrouping byPool;
        HostGrouping byHost;
        byPool.SetConnection(&connection);
        byHost.SetConnection(&connection);
        const auto groupOf = [cache](const Grouping& grouping, const QString& type, const QString& ref)
        {
            return grouping.getGroup(cache->ResolveObjectData(type, ref), type).toString();
        };
        const auto listsPool = [cache]()
        {
            return cache->GetXenSearchableObjects().contains(qMakePair(XenObjectType::Pool, QString("OpaqueRef:p")));
        };

        // C# Helpers.GetPool and Common.HostProperty: no pool, and all belongs to the only server
        QCOMPARE(groupOf(byPool, "host", "OpaqueRef:h"), QString());
        QCOMPARE(groupOf(byHost, "host", "OpaqueRef:h"), QString("OpaqueRef:h"));
        QCOMPARE(groupOf(byHost, "vm", "OpaqueRef:v"), QString("OpaqueRef:h"));
        QCOMPARE(groupOf(byHost, "sr", "OpaqueRef:s"), QString("OpaqueRef:h"));
        QVERIFY(!listsPool());

        // A pool with a name or a second server is a real one
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"name_label", "p"}, {"master", "OpaqueRef:h"}});
        QCOMPARE(groupOf(byPool, "host", "OpaqueRef:h"), QString("OpaqueRef:p"));
        QCOMPARE(groupOf(byHost, "vm", "OpaqueRef:v"), QString());
        QVERIFY(listsPool());
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"name_label", ""}, {"master", "OpaqueRef:h"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h2", QVariantMap{{"name_label", "h2"}});
        QCOMPARE(groupOf(byPool, "host", "OpaqueRef:h"), QString("OpaqueRef:p"));
        QVERIFY(listsPool());
    }

    void cacheBuildsEveryKnownType()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();

        // Every type the cache lists (cache explorer) must resolve to an object of that type
        const QStringList known = cache->GetKnownTypes();
        QVERIFY(known.size() >= 48);
        for (const QString& typeName : known)
        {
            const XenObjectType type = XenObject::TypeFromString(typeName);
            QVERIFY2(type != XenObjectType::Null, qPrintable(typeName));
            const QString ref = "OpaqueRef:" + typeName;
            cache->Update(type, ref, QVariantMap{{"uuid", typeName}});
            QSharedPointer<XenObject> object = cache->ResolveObject(type, ref);
            QVERIFY2(object, qPrintable(typeName));
            QCOMPARE(object->GetObjectType(), type);
        }

        // Server classes that used to be missing, e.g. vApps
        cache->Update(XenObjectType::VMAppliance, "OpaqueRef:app", QVariantMap{{"name_label", "app"}});
        QSharedPointer<VMAppliance> appliance = cache->ResolveObject<VMAppliance>("OpaqueRef:app");
        QVERIFY(appliance);
        QCOMPARE(appliance->GetName(), QString("app"));
    }

    void installToolsFindsToolsIsoOnIsoSrs()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        QVERIFY(!InstallPVToolsAction::FindToolsIso(&connection));

        // A disk of that name on a non-ISO SR is not the tools ISO
        cache->Update(XenObjectType::SR, "OpaqueRef:local", QVariantMap{{"content_type", "user"}, {"VDIs", QVariantList{"OpaqueRef:fake"}}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:fake", QVariantMap{{"name_label", "guest-tools.iso"}, {"SR", "OpaqueRef:local"}});
        QVERIFY(!InstallPVToolsAction::FindToolsIso(&connection));

        // XCP-ng: guest-tools.iso on the tools ISO SR
        cache->Update(XenObjectType::SR, "OpaqueRef:tools", QVariantMap{{"content_type", "iso"}, {"name_label", "XCP-ng Tools"},
                                                                       {"VDIs", QVariantList{"OpaqueRef:other", "OpaqueRef:iso"}}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:other", QVariantMap{{"name_label", "debian.iso"}, {"SR", "OpaqueRef:tools"}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:iso", QVariantMap{{"name_label", "guest-tools.iso"}, {"SR", "OpaqueRef:tools"}});
        QSharedPointer<VDI> iso = InstallPVToolsAction::FindToolsIso(&connection);
        QVERIFY(iso);
        QCOMPARE(iso->OpaqueRef(), QString("OpaqueRef:iso"));
    }

    void vtpmRulesMatchCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        auto setXapi = [&](const QString& version)
        {
            cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"software_version", QVariantMap{{"xapi", version}}}});
            cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"master", "OpaqueRef:h"}});
        };

        // Before xapi 23.11: halted, below the limit of one vTPM
        setXapi("22.27.0");
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"power_state", "Halted"}, {"VTPMs", QVariantList()}});
        QSharedPointer<VM> vm = cache->ResolveObject<VM>("OpaqueRef:vm");
        QString reason;
        QVERIFY(vm->CanAddVtpm(&reason));
        QVERIFY(reason.isEmpty());
        QVERIFY(vm->CanRemoveVtpm());

        cache->Update(XenObjectType::VTPM, "OpaqueRef:t", QVariantMap{{"VM", "OpaqueRef:vm"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"power_state", "Halted"}, {"VTPMs", QVariantList{"OpaqueRef:t"}}});
        QVERIFY(!vm->CanAddVtpm(&reason));
        QVERIFY(reason.contains("maximum number of vTPMs"));

        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"power_state", "Running"}, {"VTPMs", QVariantList()}});
        QVERIFY(!vm->CanAddVtpm(&reason));
        QVERIFY(reason.contains("shut down"));
        QVERIFY(!vm->CanRemoveVtpm(&reason));

        // xapi 23.11+: allowed_operations decides, even for a running VM
        setXapi("23.11.0");
        QVERIFY(!vm->CanAddVtpm(&reason));
        QVERIFY(reason.contains("not allowed"));
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{
            {"power_state", "Running"}, {"VTPMs", QVariantList()}, {"allowed_operations", QVariantList{"create_vtpm"}}});
        QVERIFY(vm->CanAddVtpm(&reason));
    }

    void groupHideMatchesCSharp()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        auto obj = [&](XenObjectType type, const QString& ref) { return cache->ResolveObject(type, ref); };
        const QVariantMap hiddenConfig{{"HideFromXenCenter", "true"}};

        cache->Update(XenObjectType::HostMetrics, "OpaqueRef:m-live", QVariantMap{{"live", true}});
        cache->Update(XenObjectType::HostMetrics, "OpaqueRef:m-dead", QVariantMap{{"live", false}});
        cache->Update(XenObjectType::Host, "OpaqueRef:live", QVariantMap{{"name_label", "live"}, {"metrics", "OpaqueRef:m-live"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:dead", QVariantMap{{"name_label", "dead"}, {"metrics", "OpaqueRef:m-dead"}});

        // VMs
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm-hidden", QVariantMap{{"name_label", "h"}, {"power_state", "Halted"}, {"other_config", hiddenConfig}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm-gui", QVariantMap{{"name_label", "__gui__temp"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:dom0", QVariantMap{{"name_label", "dom0"}, {"is_control_domain", true}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm-on-dead", QVariantMap{
            {"name_label", "d"}, {"power_state", "Running"}, {"resident_on", "OpaqueRef:dead"}});
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vm"), false));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vm-hidden"), false));
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vm-hidden"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vm-gui"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:dom0"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vm-on-dead"), true));

        // vTPM templates are hidden only while a host restricts vTPM
        cache->Update(XenObjectType::VM, "OpaqueRef:vtpm-tmpl", QVariantMap{
            {"name_label", "t"}, {"is_a_template", true}, {"platform", QVariantMap{{"vtpm", "true"}}}});
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vtpm-tmpl"), true)); // restrict_vtpm missing = restricted
        cache->Update(XenObjectType::Host, "OpaqueRef:live", QVariantMap{
            {"name_label", "live"}, {"metrics", "OpaqueRef:m-live"}, {"license_params", QVariantMap{{"restrict_vtpm", "false"}}}});
        cache->Update(XenObjectType::Host, "OpaqueRef:dead", QVariantMap{
            {"name_label", "dead"}, {"metrics", "OpaqueRef:m-dead"}, {"license_params", QVariantMap{{"restrict_vtpm", "false"}}}});
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::VM, "OpaqueRef:vtpm-tmpl"), false));

        // SRs
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"name_label", "sr"}, {"type", "nfs"}, {"shared", true}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr-hidden", QVariantMap{{"name_label", "h"}, {"type", "nfs"}, {"shared", true}, {"other_config", hiddenConfig}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr-tmpfs", QVariantMap{{"name_label", "mem"}, {"type", "tmpfs"}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr-tools", QVariantMap{{"name_label", "tools"}, {"type", "iso"}, {"is_tools_sr", true}});
        cache->Update(XenObjectType::PBD, "OpaqueRef:pbd", QVariantMap{{"host", "OpaqueRef:dead"}, {"SR", "OpaqueRef:sr-local"}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr-local", QVariantMap{
            {"name_label", "local"}, {"type", "ext"}, {"shared", false}, {"PBDs", QVariantList{"OpaqueRef:pbd"}}});
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr"), false));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr-hidden"), false));
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr-hidden"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr-tmpfs"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr-tools"), true));
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::SR, "OpaqueRef:sr-local"), true)); // home server not live

        // Networks: the guest installer network is shown only with hidden objects
        cache->Update(XenObjectType::Network, "OpaqueRef:himn", QVariantMap{
            {"name_label", "himn"}, {"other_config", QVariantMap{{"is_guest_installer_network", "true"}}}});
        QVERIFY(XenSearch::Group::Hide(obj(XenObjectType::Network, "OpaqueRef:himn"), false));
        QVERIFY(!XenSearch::Group::Hide(obj(XenObjectType::Network, "OpaqueRef:himn"), true));

        // VDI.Show: missing or unmanaged disks are never shown, hidden ones only with hidden objects
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi", QVariantMap{{"name_label", "d"}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi-missing", QVariantMap{{"name_label", "d"}, {"missing", true}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi-hidden", QVariantMap{{"name_label", "d"}, {"other_config", hiddenConfig}});
        QVERIFY(obj(XenObjectType::VDI, "OpaqueRef:vdi")->Show(false));
        QVERIFY(!obj(XenObjectType::VDI, "OpaqueRef:vdi-missing")->Show(true));
        QVERIFY(!obj(XenObjectType::VDI, "OpaqueRef:vdi-hidden")->Show(false));
        QVERIFY(obj(XenObjectType::VDI, "OpaqueRef:vdi-hidden")->Show(true));

        // Unresolvable objects are hidden
        QVERIFY(XenSearch::Group::Hide(QSharedPointer<XenObject>(), true));
    }

    void vmPowerActionTitles()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "MyPool"}, {"master", "OpaqueRef:h1"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h1", QVariantMap{{"name_label", "host1"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:running", QVariantMap{
            {"name_label", "vm1"}, {"power_state", "Running"}, {"resident_on", "OpaqueRef:h1"}, {"is_a_template", false}});
        cache->Update(XenObjectType::VM, "OpaqueRef:halted", QVariantMap{
            {"name_label", "vm2"}, {"power_state", "Halted"}, {"affinity", "OpaqueRef:NULL"}, {"is_a_template", false}});
        QCOMPARE(connection.GetName(), QString("MyPool"));

        // Running VM: its home is the server it runs on
        QSharedPointer<VM> running = cache->ResolveObject<VM>("OpaqueRef:running");
        VMCleanReboot reboot(running);
        QCOMPARE(reboot.GetTitle(), QString("Rebooting VM 'vm1' on 'host1'"));
        QCOMPARE(reboot.GetHost(), running->GetHome());
        VMCleanShutdown shutdown(running);
        QCOMPARE(shutdown.GetTitle(), QString("Shutting down VM 'vm1' on 'host1'"));
        VMSuspendAction suspend(running);
        QCOMPARE(suspend.GetTitle(), QString("Suspending VM 'vm1'"));

        // No home server: the connection (pool) name is used
        VMHardShutdown hardShutdown(cache->ResolveObject<VM>("OpaqueRef:halted"));
        QCOMPARE(hardShutdown.GetTitle(), QString("Shutting down VM 'vm2' on 'MyPool'"));
    }

    void operationEnded()
    {
        // Whatever the outcome, whoever waits for an operation hears about its end once, when the state is known
        const auto states = [](DelegatedAsyncOperation& operation, const std::function<void()>& run)
        {
            QList<AsyncOperation::OperationState> seen;
            connect(&operation, &AsyncOperation::ended, &operation, [&]() { seen.append(operation.GetState()); });
            run();
            return seen;
        };
        using States = QList<AsyncOperation::OperationState>;
        // Without a connection there is no session, so this one fails before it runs
        DelegatedAsyncOperation noSession(nullptr, "Fails", "", true, [](DelegatedAsyncOperation*) {});
        QCOMPARE(states(noSession, [&]() { noSession.RunSync(); }), States{AsyncOperation::Failed});

        XenConnection connection;
        XenAPI::Session session(&connection);
        DelegatedAsyncOperation good(&connection, "Good", "", true, [](DelegatedAsyncOperation*) {});
        QCOMPARE(states(good, [&]() { good.RunSync(&session); }), States{AsyncOperation::Completed});
        DelegatedAsyncOperation bad(&connection, "Bad", "", true, [](DelegatedAsyncOperation*) { throw std::runtime_error("no"); });
        QCOMPARE(states(bad, [&]() { bad.RunSync(&session); }), States{AsyncOperation::Failed});
        DelegatedAsyncOperation skipped(&connection, "Skipped", "", true, [](DelegatedAsyncOperation*) {});
        QCOMPARE(states(skipped, [&]() { skipped.Skip(); }), States{AsyncOperation::Cancelled});
    }

    void vmMaxVIFsAllowed()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();

        // No restriction anywhere: C# default of 7
        cache->Update(XenObjectType::VM, "OpaqueRef:plain", QVariantMap{{"is_a_template", false}});
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:plain")->MaxVIFsAllowed(), 7);

        // A template's own restriction applies to the template
        const QString recommendations = "<restrictions><restriction field=\"number-of-vifs\" max=\"16\" /></restrictions>";
        cache->Update(XenObjectType::VM, "OpaqueRef:tmpl", QVariantMap{
            {"is_a_template", true}, {"reference_label", "debian"}, {"recommendations", recommendations}});
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:tmpl")->MaxVIFsAllowed(), 16);

        // A VM uses the template with the same reference_label
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"is_a_template", false}, {"reference_label", "debian"}});
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:vm")->MaxVIFsAllowed(), 16);
    }

    void vmSriovRecommendation()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const QString recommendations = "<restrictions><restriction field=\"allow-network-sriov\" value=\"%1\" /></restrictions>";
        cache->Update(XenObjectType::VM, "OpaqueRef:yes", QVariantMap{
            {"is_a_template", true}, {"reference_label", "yes"}, {"recommendations", recommendations.arg(1)}});
        cache->Update(XenObjectType::VM, "OpaqueRef:no", QVariantMap{
            {"is_a_template", true}, {"reference_label", "no"}, {"recommendations", recommendations.arg(0)}});
        QVERIFY(cache->ResolveObject<VM>("OpaqueRef:yes")->HasSriovRecommendation());
        QVERIFY(!cache->ResolveObject<VM>("OpaqueRef:no")->HasSriovRecommendation());

        // A VM asks its template, and may not have one that says anything
        for (const char* label : {"yes", "no", "unknown", ""})
        {
            cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"is_a_template", false}, {"reference_label", label}});
            QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:vm")->HasSriovRecommendation(), QString(label) == "yes");
        }
    }

    // Sizes in bytes don't fit into an int
    void largeSizes()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const qint64 size = Q_INT64_C(5368709120);
        for (const QVariant& value : {QVariant(size), QVariant(QString::number(size))})
        {
            cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"memory_overhead", value}});
            cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"memory_overhead", value}});
            cache->Update(XenObjectType::VGPUType, "OpaqueRef:type", QVariantMap{{"framebuffer_size", value}});
            QCOMPARE(cache->ResolveObject<Host>("OpaqueRef:host")->MemoryOverhead(), size);
            QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:vm")->MemoryOverhead(), size);
            QCOMPARE(cache->ResolveObject<VGPUType>("OpaqueRef:type")->FramebufferSize(), size);
        }
    }

    // The call takes no pool; the server refuses it with one
    void rotatePoolSecret()
    {
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            answer = "";
            return method == "pool.rotate_secret";
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        connection.GetCache()->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"uuid", "pool"}});

        RotatePoolSecretAction action(connection.GetCache()->ResolveObject<Pool>("OpaqueRef:pool"));
        action.RunSync(&session);
        QVERIFY2(!action.HasError(), qPrintable(action.GetErrorMessage()));
        const QJsonObject request = server.recordedRequests().last();
        QCOMPARE(request.value("method").toString(), QString("pool.rotate_secret"));
        QCOMPARE(request.value("params").toArray().size(), 1);
        connection.SetSession(nullptr);
    }

    // C# Pool.ssl_legacy: one server is enough
    void poolSslLegacy()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        // Not where the setting is
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"other_config", QVariantMap{{"ssl_legacy", "true"}}}});
        const QSharedPointer<Pool> pool = cache->ResolveObject<Pool>("OpaqueRef:pool");
        const auto host = [cache](const QString& ref, bool legacy) { cache->Update(XenObjectType::Host, ref, QVariantMap{{"ssl_legacy", legacy}}); };
        host("OpaqueRef:a", false);
        host("OpaqueRef:b", false);
        QVERIFY(!pool->SSLLegacy());
        host("OpaqueRef:b", true);
        QVERIFY(pool->SSLLegacy());
    }

    void leafCoalesceAlert()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi", QVariantMap{{"uuid", "vdi-uuid"}, {"name_label", "disk0"}, {"VBDs", QVariantList{"OpaqueRef:vbd"}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:vbd", QVariantMap{{"VM", "OpaqueRef:vm"}, {"VDI", "OpaqueRef:vdi"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm1"}});

        auto make = [&](const QString& name, const QString& objUuid)
        {
            return QSharedPointer<XenLib::Alert>(XenLib::MessageAlert::ParseMessage(&connection, QVariantMap{
                {"ref", "OpaqueRef:msg"}, {"name", name}, {"cls", "VDI"}, {"obj_uuid", objUuid},
                {"body", ""}, {"priority", 5}, {"timestamp", 0}}));
        };

        auto started = make("LEAF_COALESCE_START_MESSAGE", "vdi-uuid");
        QVERIFY(dynamic_cast<XenLib::LeafCoalesceAlert*>(started.data()));
        QCOMPARE(started->GetTitle(), QString("Data merge for VM vm1 has started."));
        QCOMPARE(started->GetDescription(), QString("Data merge for VDI 'disk0' of VM 'vm1' has started, performance may be reduced."));

        auto completed = make("LEAF_COALESCE_COMPLETED", "vdi-uuid");
        QCOMPARE(completed->GetDescription(), QString("Data merge for VDI 'disk0' of VM 'vm1' has completed."));

        // VDI not in the cache: its uuid is used and the VM is unknown
        auto failed = make("LEAF_COALESCE_FAILED", "gone-uuid");
        QCOMPARE(failed->GetTitle(), QString("Data merge for VM Unknown has failed."));
        QCOMPARE(failed->GetDescription(), QString("Data merge for VDI 'gone-uuid' of VM 'Unknown' has failed."));
    }

    void messageAlertText()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"uuid", "pool-uuid"}, {"name_label", "MyPool"}, {"master", "OpaqueRef:h1"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h1", QVariantMap{{"uuid", "host-uuid-1"}, {"name_label", "host1"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h2", QVariantMap{{"uuid", "host-uuid-2"}, {"name_label", "host2"}});

        auto make = [&](const QString& name, const QString& cls, const QString& objUuid, const QString& body)
        {
            return QSharedPointer<XenLib::MessageAlert>(new XenLib::MessageAlert(&connection, QVariantMap{
                {"ref", "OpaqueRef:msg"}, {"name", name}, {"cls", cls}, {"obj_uuid", objUuid},
                {"body", body}, {"priority", 2}, {"timestamp", 0}}));
        };

        // Host in a pool: title is prefixed with the host name, body names the host
        auto hostFailed = make("HA_HOST_FAILED", "Host", "host-uuid-1", "raw body");
        QCOMPARE(hostFailed->GetTitle(), QString("host1: Server failed"));
        QCOMPARE(hostFailed->GetDescription(), QString("Server 'host1' has failed."));
        QCOMPARE(hostFailed->AppliesTo(), QString("MyPool"));

        // Pool message: no name prefix, failover tolerance variant chosen from the body
        auto dropIn = make("HA_POOL_DROP_IN_PLAN_EXISTS_FOR", "Pool", "pool-uuid", "1");
        QCOMPARE(dropIn->GetTitle(), Message::FriendlyName("HA_POOL_DROP_IN_PLAN_EXISTS_FOR"));
        QCOMPARE(dropIn->GetDescription(),
                 FriendlyNames::Format(Message::FriendlyBody("ha_pool_drop_in_plan_exists_for-1"), {"MyPool", "1"}));

        // Multipath alert with one unhealthy host
        const QString multipathBody = "Unhealthy paths:\n"
            "[20090511T16:29:22Z] host=host-uuid-2; host-name=x; pbd=p; scsi_id=s; current=1; max=2\n";
        auto multipath = make("MULTIPATH_PERIODIC_ALERT", "Host", "host-uuid-1", multipathBody);
        QCOMPARE(multipath->GetDescription(),
                 FriendlyNames::Format(Message::FriendlyBody("MULTIPATH_PERIODIC_ALERT"), {"host2", "1", "2"}));

        // Unknown message type and unresolved object: raw name and body
        auto unknown = make("SOMETHING_NEW", "VM", "missing-uuid", "raw body");
        QCOMPARE(unknown->GetTitle(), QString("SOMETHING_NEW"));
        QCOMPARE(unknown->GetDescription(), QString("raw body\nUUID: missing-uuid"));

        // The VM was deleted: its name comes from the text of the server
        const QString unpaused = Message::FriendlyName("VM_UNPAUSED");
        auto deleted = make("VM_UNPAUSED", "VM", "gone", "VM 'it's (a) VM' (uuid: gone) unpaused");
        QCOMPARE(deleted->GetTitle(), "it's (a) VM: " + unpaused);
        QCOMPARE(deleted->GetDescription(), QString("VM 'it's (a) VM' (uuid: gone) unpaused"));
        // A text about something else doesn't name it, and an empty one leaves only the UUID
        QCOMPARE(make("VM_UNPAUSED", "VM", "gone", "VM 'other' (uuid: other) unpaused")->GetTitle(), unpaused);
        QCOMPARE(make("HA_PROTECTED_VM_RESTART_FAILED", "VM", "gone", "")->GetDescription(), QString("UUID: gone"));
        // A VM that still exists is shown with the name it has now
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "renamed"}});
        QCOMPARE(make("VM_UNPAUSED", "VM", "vm-uuid", "VM 'old' (uuid: vm-uuid) unpaused")->GetTitle(), "renamed: " + unpaused);
    }
    void attachDiskEligibility_data()
    {
        QTest::addColumn<QVariantMap>("properties");
        QTest::addColumn<QVariantList>("attachments");
        QTest::addColumn<bool>("showHidden");
        QTest::addColumn<bool>("eligible");
        QTest::addColumn<bool>("readOnly");
        const QVariantList activeRW{QVariantMap{{"mode", "RW"}, {"currently_attached", true}}};
        const QVariantList activeRO{QVariantMap{{"mode", "RO"}, {"currently_attached", true}}};
        const QVariantList detachedRW{QVariantMap{{"mode", "RW"}, {"currently_attached", false}}};
        QTest::newRow("unused-user-disk") << QVariantMap{} << QVariantList{} << false << true << false;
        QTest::newRow("unmanaged-base-disk") << QVariantMap{{"managed", false}} << QVariantList{} << false << false << false;
        QTest::newRow("base-disk-hidden-even-with-show-hidden") << QVariantMap{{"managed", false}} << QVariantList{} << true << false << false;
        QTest::newRow("missing-disk") << QVariantMap{{"missing", true}} << QVariantList{} << true << false << false;
        const QVariantMap hidden{{"other_config", QVariantMap{{"HideFromXenCenter", "true"}}}};
        QTest::newRow("hidden-disk") << hidden << QVariantList{} << false << false << false;
        QTest::newRow("show-hidden-disk") << hidden << QVariantList{} << true << true << false;
        for (const QString& type : {QString("crashdump"), QString("ephemeral"), QString("suspend")})
            QTest::newRow(qPrintable(type)) << QVariantMap{{"type", type}} << QVariantList{} << false << false << false;
        QTest::newRow("read-only-disk") << QVariantMap{{"read_only", true}} << QVariantList{} << false << true << true;
        QTest::newRow("active-writer") << QVariantMap{} << activeRW << false << false << false;
        QTest::newRow("active-reader") << QVariantMap{} << activeRO << false << true << true;
        QTest::newRow("detached-writer") << QVariantMap{} << detachedRW << false << true << true;
        QTest::newRow("sharable-active-writer") << QVariantMap{{"sharable", true}} << activeRW << false << true << false;
        QTest::newRow("managed-snapshot-disk") << QVariantMap{{"is_a_snapshot", true}} << detachedRW << false << true << true;
    }

    void attachDiskEligibility()
    {
        QFETCH(QVariantMap, properties);
        QFETCH(QVariantList, attachments);
        QFETCH(bool, showHidden);
        QFETCH(bool, eligible);
        QFETCH(bool, readOnly);
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        QStringList refs;
        for (int i = 0; i < attachments.size(); ++i)
        {
            const QString ref = QString("OpaqueRef:attach-vbd-%1").arg(i);
            cache->Update(XenObjectType::VBD, ref, attachments.at(i).toMap());
            refs.append(ref);
        }
        QVariantMap record{{"type", "user"}, {"managed", true}, {"VBDs", refs}};
        for (auto it = properties.cbegin(); it != properties.cend(); ++it)
            record[it.key()] = it.value();
        cache->Update(XenObjectType::VDI, "OpaqueRef:attach-vdi", record);
        const auto vdi = cache->ResolveObject<VDI>("OpaqueRef:attach-vdi");
        bool forceReadOnly = false;
        QCOMPARE(vdi->CanAttach(showHidden, &forceReadOnly), eligible);
        if (eligible)
            QCOMPARE(forceReadOnly, readOnly);
    }

    void attachStorageVisibilityAndAccessibility()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:attach-host", QVariantMap{{"name_label", "Host"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:other-host", QVariantMap{{"name_label", "Other"}});
        QVariantMap pbd{{"host", "OpaqueRef:attach-host"}, {"currently_attached", true}};
        cache->Update(XenObjectType::PBD, "OpaqueRef:attach-pbd", pbd);
        QVariantMap record{{"name_label", "Storage"}, {"type", "lvm"},
                           {"PBDs", QStringList{"OpaqueRef:attach-pbd"}}};
        cache->Update(XenObjectType::SR, "OpaqueRef:attach-sr", record);
        const auto sr = cache->ResolveObject<SR>("OpaqueRef:attach-sr");
        const auto host = cache->ResolveObject<Host>("OpaqueRef:attach-host");
        QVERIFY(sr->IsVisible(false));
        QVERIFY(sr->CanBeSeenFrom(host));
        QVERIFY(!sr->CanBeSeenFrom(cache->ResolveObject<Host>("OpaqueRef:other-host")));
        pbd["currently_attached"] = false;
        cache->Update(XenObjectType::PBD, "OpaqueRef:attach-pbd", pbd);
        QVERIFY(!sr->CanBeSeenFrom(host));
        record["introduced_by"] = "OpaqueRef:dr-task";
        cache->Update(XenObjectType::SR, "OpaqueRef:attach-sr", record);
        QVERIFY(!sr->IsVisible(false));
        QVERIFY(sr->IsVisible(true));
        record["name_label"] = "__gui__temporary";
        cache->Update(XenObjectType::SR, "OpaqueRef:attach-sr", record);
        QVERIFY(!sr->IsVisible(true));
        record["name_label"] = "Memory";
        record["type"] = "tmpfs";
        cache->Update(XenObjectType::SR, "OpaqueRef:attach-sr", record);
        QVERIFY(!sr->IsVisible(true));
    }

    void templateClassificationPrecedence_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("builtIn");
        QTest::addColumn<bool>("isTemplate");
        QTest::addColumn<bool>("snapshot");
        QTest::addColumn<bool>("scheduled");
        QTest::addColumn<int>("expected");
        using Type = VM::VmTemplateType;
        QTest::newRow("named-custom-template") << QString("Windows Server backup") << false << true << false << false << int(Type::Custom);
        QTest::newRow("server-before-windows") << QString("Windows Server 2022") << true << true << false << false << int(Type::WindowsServer);
        QTest::newRow("legacy-before-server") << QString("Legacy Windows Server") << true << true << false << false << int(Type::LegacyWindows);
        QTest::newRow("yinhe-before-kylin") << QString("Yinhe Kylin") << true << true << false << false << int(Type::YinheKylin);
        QTest::newRow("unknown-built-in") << QString("Other install media") << true << true << false << false << int(Type::Misc);
        QTest::newRow("snapshot-before-os") << QString("Windows Server snapshot") << true << true << true << false << int(Type::Snapshot);
        QTest::newRow("scheduled-before-snapshot") << QString("Scheduled snapshot") << false << true << true << true << int(Type::SnapshotFromVmpp);
        QTest::newRow("regular-vm") << QString("Ubuntu") << true << false << false << false << int(Type::NoTemplate);
    }

    void templateClassificationPrecedence()
    {
        QFETCH(QString, name);
        QFETCH(bool, builtIn);
        QFETCH(bool, isTemplate);
        QFETCH(bool, snapshot);
        QFETCH(bool, scheduled);
        QFETCH(int, expected);
        QVariantMap data{{"name_label", name}, {"is_a_template", isTemplate},
                         {"is_a_snapshot", snapshot}, {"is_snapshot_from_vmpp", scheduled}};
        if (builtIn)
            data["other_config"] = QVariantMap{{"default_template", "false"}};
        const auto vm = makeVm("template-classification", data);
        QCOMPARE(int(vm->TemplateType()), expected);
    }

    void diskDeviceSelection_data()
    {
        QTest::addColumn<bool>("create");
        QTest::addColumn<int>("devices");
        QTest::addColumn<bool>("existingBootable");
        QTest::addColumn<bool>("plugFails");
        QTest::newRow("create-fills-gap-before-dvd") << true << int(TransportTestServer::DiskDevices) << true << false;
        QTest::newRow("attach-fills-gap-before-dvd") << false << int(TransportTestServer::DiskDevices) << true << false;
        QTest::newRow("create-full-no-orphan-vdi") << true << int(TransportTestServer::EmptyDevices) << true << false;
        QTest::newRow("attach-full") << false << int(TransportTestServer::EmptyDevices) << true << false;
        QTest::newRow("first-created-disk-bootable") << true << int(TransportTestServer::BootDevice) << false << false;
        QTest::newRow("keep-existing-bootable-disk") << true << int(TransportTestServer::BootDevice) << true << false;
        QTest::newRow("first-attached-disk-bootable") << false << int(TransportTestServer::BootDevice) << false << false;
        QTest::newRow("propagate-hotplug-error") << true << int(TransportTestServer::DiskDevices) << true << true;
    }

    void diskDeviceSelection()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, create);
        QFETCH(int, devices);
        QFETCH(bool, existingBootable);
        QFETCH(bool, plugFails);
        const bool full = devices == TransportTestServer::EmptyDevices;
        QVector<TransportTestServer::Reply> replies{TransportTestServer::Login, TransportTestServer::Reply(devices)};
        if (!full)
        {
            if (create)
                replies.append(TransportTestServer::CreatedVDI);
            replies.append(TransportTestServer::CreatedVBD);
            replies.append(plugFails ? TransportTestServer::PlugAllowed : TransportTestServer::Close);
            replies.append(plugFails ? TransportTestServer::ApiFailure : TransportTestServer::RunningVM);
        }
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), replies);
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:disk-vm",
                      QVariantMap{{"name_label", "Disk VM"}, {"power_state", "Running"},
                                  {"VBDs", QStringList{"OpaqueRef:disk", "OpaqueRef:dvd"}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:disk",
                      QVariantMap{{"VM", "OpaqueRef:disk-vm"}, {"userdevice", devices == TransportTestServer::BootDevice ? "2" : "0"},
                                  {"type", "Disk"}, {"bootable", existingBootable}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:dvd",
                      QVariantMap{{"VM", "OpaqueRef:disk-vm"}, {"userdevice", "3"}, {"type", "CD"}});
        const auto vm = cache->ResolveObject<VM>("OpaqueRef:disk-vm");
        QVariantMap vbd{{"VM", vm->OpaqueRef()}, {"VDI", "OpaqueRef:existing-vdi"},
                        {"type", "Disk"}, {"empty", false}, {"mode", "RW"}};
        CreateDiskAction createAction(QVariantMap{{"name_label", "New disk"}}, vbd, vm);
        VbdCreateAndPlugAction attachAction(vm, vbd, "Existing disk");
        QSignalSpy createInstructions(&createAction, &CreateDiskAction::showUserInstruction);
        QSignalSpy attachInstructions(&attachAction, &VbdCreateAndPlugAction::showUserInstruction);
        AsyncOperation* action = create ? static_cast<AsyncOperation*>(&createAction) : &attachAction;
        action->RunSync(&session);
        QCOMPARE(action->HasError(), full || plugFails);
        QCOMPARE(create ? createInstructions.count() : attachInstructions.count(), !full && !plugFails ? 1 : 0);
        QStringList methods;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QString method = request.value("method").toString();
            methods.append(method);
            if (method == "VBD.create")
            {
                const QJsonObject record = request.value("params").toArray().at(1).toObject();
                QCOMPARE(record.value("userdevice").toString(), devices == TransportTestServer::BootDevice ? QString("0") : QString("1"));
                QCOMPARE(record.value("bootable").toBool(), devices == TransportTestServer::BootDevice && (!create || !existingBootable));
                QCOMPARE(record.value("other_config").toObject().contains("owner"), create);
                // Without any one of these the server refuses the whole record
                for (const char* field : {"VM", "VDI", "userdevice", "bootable", "mode", "type", "empty", "other_config", "qos_algorithm_type", "qos_algorithm_params"})
                    QVERIFY2(record.contains(field), field);
            }
        }
        QCOMPARE(methods.count("VM.get_allowed_VBD_devices"), 1);
        QCOMPARE(methods.count("VDI.create"), create && !full ? 1 : 0);
        QCOMPARE(methods.count("VBD.create"), full ? 0 : 1);
        QCOMPARE(methods.count("Async.VBD.plug"), plugFails ? 1 : 0);
        if (create && !full)
            QVERIFY(methods.indexOf("VM.get_allowed_VBD_devices") < methods.indexOf("VDI.create"));
        connection.SetSession(nullptr);
    }

    // The cache may be behind: writing its whole other_config would undo what was just saved
    void settingsChangeOnlyTheirOwnKey()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        QJsonObject otherConfig{{"folder", "/new"}, {"auto_poweron", "false"}};
        bool refuse = false;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QMutexLocker locker(&mutex);
            if (method == "session.login_with_password")
                return false;
            answer = "";
            if (method.contains("other_config") && refuse)
                answer = QJsonObject{{"api_error", QJsonArray{"RBAC_PERMISSION_DENIED"}}};
            else if (method.endsWith(".remove_from_other_config"))
                otherConfig.remove(params.at(2).toString());
            else if (method.endsWith(".add_to_other_config"))
                otherConfig.insert(params.at(2).toString(), params.at(3));
            else if (method.endsWith(".set_other_config"))
                otherConfig = params.at(2).toObject();
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}, {"other_config", QVariantMap{{"folder", "/old"}}}});
        cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        const QSharedPointer<Pool> pool = cache->ResolveObject<Pool>("OpaqueRef:pool");
        const auto current = [&]()
        {
            const QMutexLocker locker(&mutex);
            return otherConfig;
        };

        ChangeHostAutostartAction autostart(cache->ResolveObject<Host>("OpaqueRef:host"), true);
        autostart.RunSync(&session);
        QVERIFY(!autostart.HasError());
        QCOMPARE(current(), (QJsonObject{{"folder", "/new"}, {"auto_poweron", "true"}}));

        SetPoolPropertyAction choose(pool, "xo_migration_network", "network-uuid", "");
        choose.RunSync(&session);
        QVERIFY(!choose.HasError());
        QCOMPARE(current(), (QJsonObject{{"folder", "/new"}, {"auto_poweron", "true"}, {"xo:migrationNetwork", "network-uuid"}}));

        SetPoolPropertyAction clear(pool, "xo_migration_network", QString(), "");
        clear.RunSync(&session);
        QVERIFY(!clear.HasError());
        QCOMPARE(current(), (QJsonObject{{"folder", "/new"}, {"auto_poweron", "true"}}));

        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"other_config", QVariantMap{{"folder", "/old"}}}});
        PerfmonDefinitionAction alerts(&connection, "OpaqueRef:vm", "vm", {{"cpu_usage", 0.5, 60, 60}}, true);
        alerts.RunSync(&session);
        QVERIFY(!alerts.HasError());
        QCOMPARE(current().keys(), (QStringList{"auto_poweron", "folder", "perfmon"}));
        QCOMPARE(current().value("folder").toString(), QString("/new"));
        PerfmonDefinitionAction noAlerts(&connection, "OpaqueRef:vm", "vm", {}, true);
        noAlerts.RunSync(&session);
        QVERIFY(!noAlerts.HasError());
        QCOMPARE(current(), (QJsonObject{{"folder", "/new"}, {"auto_poweron", "true"}}));
        for (const QJsonObject& request : server.recordedRequests())
            QVERIFY(!request.value("method").toString().startsWith("vm.")); // the server's names are case sensitive

        {
            const QMutexLocker locker(&mutex);
            refuse = true;
        }
        ChangeHostAutostartAction refused(cache->ResolveObject<Host>("OpaqueRef:host"), false);
        refused.RunSync(&session);
        QVERIFY(refused.HasError());
    }

    // An unknown position must not unplug the disk of a running VM
    void diskPositionMustBeKnown()
    {
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "VM.get_power_state")
                answer = "Running";
            else if (method == "VBD.get_currently_attached")
                answer = true;
            else if (method == "VBD.get_allowed_operations")
                answer = QJsonArray{"unplug"};
            else if (method == "VBD.get_mode")
                answer = "RW";
            else if (method == "VBD.get_qos_algorithm_params")
                answer = QJsonObject();
            else if (method.startsWith("VBD."))
                answer = "";
            else
                return false;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        const auto changes = [&server]()
        {
            QStringList methods;
            for (const QJsonObject& request : server.recordedRequests())
            {
                const QString method = request.value("method").toString();
                if (method == "VBD.unplug" || method == "VBD.set_userdevice")
                    methods.append(method);
            }
            return methods;
        };

        VbdEditAction unknown("OpaqueRef:vbd", "RW", 0, true, QString(), QString(), true);
        unknown.RunSync(&session);
        QVERIFY(unknown.HasError());
        QCOMPARE(changes(), QStringList());

        VbdEditAction known("OpaqueRef:vbd", "RW", 0, true, QString(), "2", true);
        known.RunSync(&session);
        QVERIFY(!known.HasError());
        QCOMPARE(changes(), (QStringList{"VBD.unplug", "VBD.set_userdevice"}));
    }

    void lostTaskIsNotFinished_data()
    {
        QTest::addColumn<QString>("answer"); // After the first one, which says that the task is running
        QTest::addColumn<bool>("connected");
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("result");
        const QString lost = "The connection to the server was lost";
        QTest::newRow("interrupted for a moment") << "cut once" << true << "poll" << "" << "value";
        QTest::newRow("connection lost") << "cut" << false << "poll" << lost << "";
        QTest::newRow("task removed") << "HANDLE_INVALID task" << true << "poll" << "" << "";
        QTest::newRow("another object removed") << "HANDLE_INVALID VM" << true << "poll" << "." << "";
        QTest::newRow("session ended") << "SESSION_INVALID OpaqueRef:s" << true << "poll" << "." << "";
        QTest::newRow("coordinator restarted") << "cut" << false << "restart c" << "" << "";
        QTest::newRow("coordinator restarted already") << "SESSION_INVALID OpaqueRef:s" << false << "restart c" << "" << "";
        QTest::newRow("lost while a member restarts") << "cut" << false << "restart m" << lost << "";
    }

    void lostTaskIsNotFinished()
    {
        QFETCH(QString, answer);
        QFETCH(bool, connected);
        QFETCH(QString, action);
        QFETCH(QString, error);
        QFETCH(QString, result);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   {TransportTestServer::Login});
        server.setKeepAlive();
        std::atomic<int> polls{0};
        server.setHandler([&polls, answer](const QString& method, const QJsonArray&, QJsonValue& value)
        {
            value = "";
            if (method == "session.login_with_password")
                return false;
            if (method == "Async.host.restart_agent")
                value = "OpaqueRef:task";
            if (method != "task.get_record")
                return true;
            const int poll = ++polls;
            if (poll == 1)
                value = QJsonObject{{"status", "pending"}, {"progress", 0.5}};
            else if (answer == "cut" || (answer == "cut once" && poll == 2))
                value = QJsonObject{{"cut_off", true}};
            else if (answer == "cut once")
                value = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "<value>value</value>"}};
            else
                value = QJsonObject{{"api_error", QJsonArray::fromStringList(answer.split(' ') << "OpaqueRef:x")}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection transport; // The action's own one
        QVERIFY(transport.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(transport.IsTransportConnected() && transport.IsConnected(), 5000);
        XenAPI::Session session(&transport);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        XenConnection main; // Never connected, as after it was lost
        XenConnection* connection = connected ? &transport : &main;
        connection->GetCache()->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"uuid", "p"}, {"master", "OpaqueRef:c"}});
        for (const char* host : {"c", "m"})
            connection->GetCache()->Update(XenObjectType::Host, QString("OpaqueRef:") + host, QVariantMap{{"uuid", host}, {"name_label", host}});

        std::unique_ptr<AsyncOperation> operation;
        if (action == "poll")
            operation.reset(new PollingTestAction(connection));
        else
            operation.reset(new RestartToolstackAction(connection->GetCache()->ResolveObject<Host>("OpaqueRef:" + action.right(1)), nullptr));
        operation->RunSync(&session);
        QCOMPARE(operation->HasError(), !error.isEmpty());
        QVERIFY2(operation->GetErrorMessage().contains(error), qPrintable(operation->GetErrorMessage()));
        QCOMPARE(operation->GetResult(), result);
        QCOMPARE(polls.load(), answer == "cut once" ? 3 : 2);
    }

    void movedDiskIsPluggedInAgain_data()
    {
        QTest::addColumn<QString>("other");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QStringList>("attached");
        QTest::addColumn<QString>("refused");
        QTest::addColumn<QStringList>("changes");
        QTest::addColumn<bool>("fails");
        const QStringList both{"a", "b"};
        QTest::newRow("free position") << "" << "Running" << both << "" << QStringList{"unplug a", "set a 1", "plug a"} << false;
        QTest::newRow("swapped") << "b" << "Running" << both << "" << QStringList{"unplug b", "unplug a", "set b 0", "set a 1", "plug b", "plug a"} << false;
        QTest::newRow("halted") << "b" << "Halted" << QStringList() << "" << QStringList{"set b 0", "set a 1"} << false;
        QTest::newRow("other was unplugged") << "b" << "Running" << QStringList{"a"} << "" << QStringList{"unplug a", "set b 0", "set a 1", "plug a"} << false;
        QTest::newRow("in use") << "b" << "Running" << both << "unplug a" << QStringList{"unplug b", "unplug a", "plug b"} << true;
        QTest::newRow("not plugged in") << "b" << "Running" << both << "plug b"
                                        << QStringList{"unplug b", "unplug a", "set b 0", "set a 1", "plug b", "plug a"} << true;
    }

    void movedDiskIsPluggedInAgain()
    {
        QFETCH(QString, other);
        QFETCH(QString, state);
        QFETCH(QStringList, attached);
        QFETCH(QString, refused);
        QFETCH(QStringList, changes);
        QFETCH(bool, fails);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        QStringList made;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            const QMutexLocker locker(&mutex);
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            answer = "";
            if (method == "VM.get_power_state")
                answer = state;
            else if (method == "VBD.get_currently_attached")
                answer = attached.contains(ref);
            else if (method == "VBD.get_allowed_operations")
                answer = QJsonArray{attached.contains(ref) ? "unplug" : "plug"};
            else if (method == "VBD.get_mode")
                answer = "RW";
            else if (method == "VBD.get_qos_algorithm_params")
                answer = QJsonObject();
            else if (method == "VBD.get_userdevice")
                answer = "0";
            else if (method == "VBD.unplug" || method == "VBD.plug" || method == "VBD.set_userdevice")
            {
                const QString change = method == "VBD.set_userdevice" ? "set " + ref + " " + params.at(2).toString() : method.mid(4) + " " + ref;
                made.append(change);
                if (change == refused)
                    answer = QJsonObject{{"api_error", QJsonArray{"DEVICE_DETACH_REJECTED", "VBD", ref, "busy"}}};
                else if (method == "VBD.unplug")
                    attached.removeAll(ref);
                else if (method == "VBD.plug")
                    attached.append(ref);
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);

        VbdEditAction action("a", "RW", 0, true, other, "1", true);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), fails);
        const QMutexLocker locker(&mutex);
        QCOMPARE(made, changes);
    }

    // Removing the network of a physical NIC would make the servers forget the NIC
    void networksAreAutomaticUnlessTurnedOff()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const auto automatic = [cache](const QVariantMap& otherConfig)
        {
            cache->Update(XenObjectType::Network, "network", QVariantMap{{"name_label", "network"}, {"other_config", otherConfig}});
            return cache->ResolveObject<Network>("network")->IsAutomatic();
        };
        QVERIFY(automatic({})); // For example made with xe
        QVERIFY(automatic({{"automatic", "true"}}));
        QVERIFY(!automatic({{"automatic", "false"}}));
    }

    void networkOfPhysicalNicIsRecognised()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const auto network = [cache](const QString& ref, const QVariantMap& pif)
        {
            QVariantMap record{{"VLAN", -1}};
            for (auto it = pif.constBegin(); it != pif.constEnd(); ++it)
                record.insert(it.key(), it.value());
            cache->Update(XenObjectType::PIF, "pif-" + ref, record);
            cache->Update(XenObjectType::Network, ref, QVariantMap{{"name_label", ref}, {"PIFs", QStringList{"pif-" + ref}}});
            return cache->ResolveObject<Network>(ref);
        };
        QVERIFY(network("nic", {})->HasPhysicalNonBondNIC());
        QVERIFY(network("member", {{"bond_slave_of", "bond"}})->HasPhysicalNonBondNIC());
        QVERIFY(!network("bond", {{"bond_master_of", QStringList{"bond"}}})->HasPhysicalNonBondNIC());
        QVERIFY(!network("vlan", {{"VLAN", 5}})->HasPhysicalNonBondNIC());
        QVERIFY(!network("tunnel", {{"tunnel_access_PIF_of", QStringList{"tunnel"}}})->HasPhysicalNonBondNIC());
        QVERIFY(!network("sriov", {{"sriov_logical_PIF_of", QStringList{"sriov"}}})->HasPhysicalNonBondNIC());
        cache->Update(XenObjectType::Network, "internal", QVariantMap{{"name_label", "internal"}});
        QVERIFY(!cache->ResolveObject<Network>("internal")->HasPhysicalNonBondNIC());
    }

    void newVmOwnsOnlyTheDisksMadeForIt_data()
    {
        QTest::addColumn<bool>("fails");
        QTest::newRow("created") << false;
        QTest::newRow("failed") << true;
    }

    void newVmOwnsOnlyTheDisksMadeForIt()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, fails);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        QJsonObject vbds;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QMutexLocker locker(&mutex);
            const QString ref = params.at(1).toString();
            if (method == "Async.VM.clone")
                answer = "task:OpaqueRef:new";
            else if (method == "Async.VDI.create")
                answer = "task:OpaqueRef:created-vdi";
            else if (method == "Async.VBD.create")
            {
                const QString vbd = QString("OpaqueRef:vbd%1").arg(vbds.size());
                vbds.insert(vbd, params.at(1));
                answer = "task:" + vbd;
            } else if (method.startsWith("Async."))
                answer = "task:";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ref.mid(5)}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"VBDs", ref == "OpaqueRef:new" ? QJsonArray::fromStringList(vbds.keys()) : QJsonArray()}, {"HVM_boot_policy", "BIOS order"}};
            else if (method == "VBD.get_record")
                answer = vbds.value(ref);
            else if (method == "VDI.get_record")
                answer = QJsonObject{{"SR", "OpaqueRef:sr"}};
            else if (method == "VM.get_allowed_VBD_devices")
                answer = QJsonArray{"0", "1", "2"};
            else if (method == "VM.set_suspend_SR" && fails)
                answer = QJsonObject{{"api_error", QJsonArray{"SR_NOT_ATTACHED"}}};
            else if (method != "session.login_with_password")
                answer = "";
            else
                return false;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", QVariantMap{{"name_label", "template"}, {"is_a_template", true}});
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"name_label", "new"}});

        CreateVMAction::DiskConfig created;
        created.srRef = "OpaqueRef:sr";
        created.device = "0";
        created.sizeBytes = 1024;
        CreateVMAction::DiskConfig ofTemplate;
        ofTemplate.srRef = "OpaqueRef:sr";
        ofTemplate.device = "1";
        ofTemplate.vdiRef = "OpaqueRef:template-vdi";
        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod::None, "", "", "",
                              CreateVMAction::BootMode::Auto, "", 1, 1, 0, 0, 0, 0, {created, ofTemplate}, {}, false, false, {}, false);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), fails);

        QStringList owned, notOwned, destroyed;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QJsonArray params = request.value("params").toArray();
            const QJsonObject record = params.at(1).toObject();
            if (request.value("method").toString() == "Async.VBD.create")
                (record.value("other_config").toObject().contains("owner") ? owned : notOwned) << record.value("VDI").toString();
            else if (request.value("method").toString() == "VDI.destroy")
                destroyed << params.at(1).toString();
        }
        QCOMPARE(owned, QStringList("OpaqueRef:created-vdi"));
        QCOMPARE(notOwned, QStringList("OpaqueRef:template-vdi"));
        QCOMPARE(destroyed, fails ? QStringList("OpaqueRef:created-vdi") : QStringList());
    }

    void newDvdDriveReportsFailure_data()
    {
        QTest::addColumn<bool>("refused");
        QTest::newRow("created") << false;
        QTest::newRow("refused") << true;
    }

    void newDvdDriveReportsFailure()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, refused);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([refused](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            if (method == "VM.get_allowed_VBD_devices")
                answer = QJsonArray{"1", "3"};
            else if (method == "VBD.create" && refused)
                answer = QJsonObject{{"api_error", QJsonArray{"DEVICE_ALREADY_EXISTS", "3"}}};
            else if (method == "VBD.create")
                answer = "OpaqueRef:dvd";
            else if (method == "VBD.get_allowed_operations")
                answer = QJsonArray();
            else
                answer = "";
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"power_state", "Halted"}, {"HVM_boot_policy", "BIOS order"}});

        CreateCdDriveAction action(connection.GetCache()->ResolveObject<VM>("OpaqueRef:vm"));
        QSignalSpy completed(&action, &AsyncOperation::completed);
        // As in the application, the work is done on a thread other than that of the action
        QThread* worker = QThread::create([&action, &session]() { action.RunSync(&session); });
        worker->start();
        QVERIFY(worker->wait(10000));
        delete worker;
        QCOMPARE(action.HasError(), refused);
        QCOMPARE(action.IsCompleted(), !refused);
        QCoreApplication::processEvents();
        QCOMPARE(completed.count(), refused ? 0 : 1);
    }

    void snapshotDiskIsRecognisedWithoutItsOriginal()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VDI, "orphan", QVariantMap{{"is_a_snapshot", true}, {"snapshot_of", "OpaqueRef:NULL"}});
        cache->Update(XenObjectType::VDI, "disk", QVariantMap{{"is_a_snapshot", false}, {"snapshot_of", "OpaqueRef:NULL"}});
        QVERIFY(cache->ResolveObject<VDI>("orphan")->IsSnapshot());
        QVERIFY(!cache->ResolveObject<VDI>("disk")->IsSnapshot());
    }

    void newVmGetsTheChosenVcpus_data()
    {
        QTest::addColumn<int>("ofTemplate");
        QTest::addColumn<int>("startup");
        QTest::addColumn<int>("max");
        QTest::newRow("fewer") << 4 << 1 << 2;
        QTest::newRow("more") << 1 << 4 << 8;
    }

    // At no time may a VM start with more vCPUs than its maximum
    void newVmGetsTheChosenVcpus()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, ofTemplate);
        QFETCH(int, startup);
        QFETCH(int, max);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        int startupNow = ofTemplate;
        int maxNow = ofTemplate;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QMutexLocker locker(&mutex);
            const int value = params.at(2).toVariant().toInt();
            const QJsonObject refused{{"api_error", QJsonArray{"INVALID_VALUE", "VCPUs", QString::number(value)}}};
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method == "Async.VM.clone")
                answer = "task:OpaqueRef:new";
            else if (method.startsWith("Async."))
                answer = "task:";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", params.at(1).toString().mid(5)}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"VCPUs_at_startup", QString::number(startupNow)}, {"VCPUs_max", QString::number(maxNow)}, {"HVM_boot_policy", "BIOS order"}};
            else if (method == "VM.set_VCPUs_max" && value < startupNow)
                answer = refused;
            else if (method == "VM.set_VCPUs_max")
                maxNow = value;
            else if (method == "VM.set_VCPUs_at_startup" && value > maxNow)
                answer = refused;
            else if (method == "VM.set_VCPUs_at_startup")
                startupNow = value;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", QVariantMap{{"name_label", "template"}, {"is_a_template", true}});
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"name_label", "new"}});

        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod::None, "", "", "",
                              CreateVMAction::BootMode::Auto, "", max, startup, 0, 0, 0, 0, {}, {}, false, false, {}, false);
        action.RunSync(&session);
        QVERIFY2(!action.HasError(), qPrintable(action.GetErrorMessage()));
        const QMutexLocker locker(&mutex);
        QCOMPARE(startupNow, startup);
        QCOMPARE(maxNow, max);
    }

    void newVmNeedsItsInstallationDisc_data()
    {
        QTest::addColumn<QString>("failing");
        QTest::newRow("inserted") << "";
        QTest::newRow("not inserted") << "Async.VBD.insert";
        QTest::newRow("old disc not ejected") << "Async.VBD.eject";
    }

    void newVmNeedsItsInstallationDisc()
    {
        QFETCH(QString, failing);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([failing](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method.startsWith("Async."))
                answer = method;
            else if (method == "task.get_record" && ref == failing)
                answer = QJsonObject{{"status", "failure"}, {"error_info", QJsonArray{"SR_BACKEND_FAILURE", "no disc"}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ref == "Async.VM.clone" ? "OpaqueRef:new" : ""}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"power_state", "Halted"}, {"VBDs", QJsonArray{"OpaqueRef:cd"}}};
            else if (method == "VBD.get_record")
                answer = QJsonObject{{"type", "CD"}, {"userdevice", "3"}, {"empty", false}, {"VDI", "OpaqueRef:tools"}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", QVariantMap{{"name_label", "template"}, {"is_a_template", true}});
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"name_label", "new"}});

        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod::CD, "", "OpaqueRef:iso", "",
                              CreateVMAction::BootMode::Auto, "", 0, 0, 0, 0, 0, 0, {}, {}, false, false, {}, false);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), !failing.isEmpty());
        QStringList inserted, destroyed;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QJsonArray params = request.value("params").toArray();
            const QString method = request.value("method").toString();
            if (method == "Async.VBD.insert")
                inserted << params.at(1).toString() + " " + params.at(2).toString();
            else if (method.endsWith("VM.destroy"))
                destroyed << params.at(1).toString();
        }
        QCOMPARE(inserted, failing.endsWith("eject") ? QStringList() : QStringList{"OpaqueRef:cd OpaqueRef:iso"});
        QCOMPARE(destroyed, failing.isEmpty() ? QStringList() : QStringList{"OpaqueRef:new"}); // Not left behind half-made
    }

    void newVmGetsAllVgpus_data()
    {
        QTest::addColumn<bool>("fails");
        QTest::newRow("created") << false;
        QTest::newRow("refused") << true;
    }

    // The template has one, and another one was added in the wizard
    void newVmGetsAllVgpus()
    {
        QFETCH(bool, fails);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([fails](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method.startsWith("Async."))
                answer = method;
            else if (method == "task.get_record" && fails && ref == "Async.VGPU.create")
                answer = QJsonObject{{"status", "failure"}, {"error_info", QJsonArray{"VM_PCI_BUS_FULL", "OpaqueRef:new"}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ref == "Async.VM.clone" ? "OpaqueRef:new" : ""}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"power_state", "Halted"}, {"VGPUs", QJsonArray{"OpaqueRef:copy"}}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", QVariantMap{{"name_label", "template"}, {"is_a_template", true}});
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"name_label", "new"}});

        const QVariantList vgpus{QVariantMap{{"opaque_ref", "OpaqueRef:original"}, {"GPU_group", "group"}, {"type", "small"}, {"device", "0"}},
                                 QVariantMap{{"opaque_ref", ""}, {"GPU_group", "group"}, {"type", "big"}, {"device", "1"}}};
        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod::None, "", "", "",
                              CreateVMAction::BootMode::Auto, "", 0, 0, 0, 0, 0, 0, {}, {}, false, false, vgpus, true);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), fails);
        QCOMPARE(action.GetErrorMessage().startsWith("The VM was created, but"), fails);
        QStringList changes;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QJsonArray params = request.value("params").toArray();
            const QString method = request.value("method").toString();
            if (method == "Async.VGPU.create")
                changes << "create " + params.at(1).toString() + " " + params.at(3).toString() + " " + params.at(5).toString();
            else if (method.endsWith(".destroy") && !method.startsWith("task."))
                changes << method + " " + params.at(1).toString();
        }
        QStringList expected{"VGPU.destroy OpaqueRef:copy", "create OpaqueRef:new 0 small"};
        if (!fails)
            expected << "create OpaqueRef:new 1 big";
        QCOMPARE(changes, expected);
    }

    // Each setting is written with the whole map that it is in, which must not undo another one
    void newVmKeepsAllItsBootSettings()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        QJsonObject platform{{"viridian", "true"}};
        QJsonObject bootParams{{"order", "dc"}, {"kept", "yes"}};
        QStringList vtpms;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QMutexLocker locker(&mutex);
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method == "Async.VM.clone")
                answer = "task:OpaqueRef:new";
            else if (method.startsWith("Async."))
                answer = "task:";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", params.at(1).toString().mid(5)}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"platform", platform}, {"HVM_boot_params", bootParams}, {"HVM_boot_policy", "BIOS order"}};
            else if (method == "VM.set_platform")
                platform = params.at(2).toObject();
            else if (method == "VM.set_HVM_boot_params")
                bootParams = params.at(2).toObject();
            else if (method == "VTPM.create")
            {
                vtpms.append(params.at(1).toString());
                answer = "OpaqueRef:vtpm";
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", QVariantMap{{"name_label", "template"}, {"is_a_template", true}});
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", QVariantMap{{"name_label", "new"}});

        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod::Network, "", "", "",
                              CreateVMAction::BootMode::SecureUefi, "", 0, 0, 0, 0, 0, 2, {}, {}, false, true, {}, false);
        action.RunSync(&session);
        QVERIFY2(!action.HasError(), qPrintable(action.GetErrorMessage()));
        const QMutexLocker locker(&mutex);
        QCOMPARE(platform, (QJsonObject{{"viridian", "true"}, {"cores-per-socket", "2"}, {"secureboot", "true"}}));
        QCOMPARE(bootParams, (QJsonObject{{"order", "ndc"}, {"kept", "yes"}, {"firmware", "uefi"}}));
        QCOMPARE(vtpms, QStringList("OpaqueRef:new"));
    }

    void powerOnSettingsAreSaved_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QStringList>("calls");
        QTest::addColumn<bool>("refused");
        const QStringList plain{"host.set_power_on_mode"};
        const QStringList secret{"secret.create", "secret.get_uuid", "host.set_power_on_mode"};
        QTest::newRow("disabled") << int(PowerOnMode::Disabled) << "" << plain << false;
        QTest::newRow("wake on lan") << int(PowerOnMode::WakeOnLAN) << "wake-on-lan" << plain << false;
        QTest::newRow("DRAC") << int(PowerOnMode::DRAC) << "DRAC" << secret << false;
        QTest::newRow("custom") << int(PowerOnMode::Custom) << "own" << secret << false;
        QTest::newRow("refused") << int(PowerOnMode::DRAC) << "DRAC" << secret + QStringList{"secret.get_by_uuid", "secret.destroy"} << true;
    }

    void powerOnSettingsAreSaved()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, type);
        QFETCH(QString, mode);
        QFETCH(QStringList, calls);
        QFETCH(bool, refused);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([refused](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            if (method == "secret.create" || method == "secret.get_by_uuid")
                answer = "OpaqueRef:secret";
            else if (method == "secret.get_uuid")
                answer = "secret-uuid";
            else if (method == "host.set_power_on_mode" && refused)
                answer = QJsonObject{{"api_error", QJsonArray{"HOST_POWER_ON_NOT_CONFIGURED", "h"}}};
            else
                answer = "";
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        PowerOnMode settings;
        settings.type = PowerOnMode::Type(type);
        settings.customMode = "own";
        settings.ipAddress = "10.0.0.9";
        settings.username = "root";
        settings.password = "password";
        settings.customConfig = {{"key", "value"}, {"power_on_password_secret", "password"}};
        XenConnection outer; // In the application, the sessions have the network connections
        SavePowerOnSettingsAction action(&outer, {{"OpaqueRef:host", settings}}, true);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), refused);

        QStringList made;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QString method = request.value("method").toString();
            const QJsonArray params = request.value("params").toArray();
            if (method.startsWith("secret.") || method.startsWith("host.set_"))
                made << method;
            if (method == "secret.create")
                QCOMPARE(params.at(1).toObject().value("value").toString(), QString("password"));
            if (method != "host.set_power_on_mode")
                continue;
            QCOMPARE(params.at(1).toString(), QString("OpaqueRef:host"));
            QCOMPARE(params.at(2).toString(), mode);
            QJsonObject config;
            if (type == PowerOnMode::DRAC)
                config = {{"power_on_ip", "10.0.0.9"}, {"power_on_user", "root"}, {"power_on_password_secret", "secret-uuid"}};
            else if (type == PowerOnMode::Custom)
                config = {{"key", "value"}, {"power_on_password_secret", "secret-uuid"}};
            QCOMPARE(params.at(3).toObject(), config);
        }
        QCOMPARE(made, calls);
    }

    void newVmGetsTheChoicesOfTheWizard_data()
    {
        QTest::addColumn<QVariantMap>("source"); // The template
        QTest::addColumn<int>("method");
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("homeServer");
        QTest::addColumn<bool>("copyBiosStrings");
        QTest::addColumn<QStringList>("made");
        const int none = int(CreateVMAction::InstallMethod::None), cd = int(CreateVMAction::InstallMethod::CD), network = int(CreateVMAction::InstallMethod::Network);
        const auto pv = [](const QString& loader, const QString& distro) { return QVariantMap{{"PV_bootloader", loader}, {"PV_args", "old"}, {"affinity", "OpaqueRef:NULL"}, {"other_config", QVariantMap{{"install-distro", distro}}}}; };
        const QVariantMap hvm{{"HVM_boot_policy", "BIOS order"}, {"affinity", "OpaqueRef:h1"}};
        const QString args = "VM.set_PV_args OpaqueRef:new ", repository = "VM.add_to_other_config OpaqueRef:new install-repository ";
        QTest::newRow("PV, address") << pv("eliloader", "debianlike") << network << "nfs://server/debian" << "" << false << QStringList{repository + "nfs://server/debian", args};
        QTest::newRow("PV, address on NFS") << pv("eliloader", "rhlike") << network << "nfs://server/centos/5" << "" << false << QStringList{repository + "nfs:server:/centos/5", args};
        QTest::newRow("PV, web address") << pv("eliloader", "rhlike") << network << "http://server/centos/5" << "" << false << QStringList{repository + "http://server/centos/5", args};
        QTest::newRow("PV, CD") << pv("eliloader", "rhlike") << cd << "" << "OpaqueRef:h2" << false << QStringList{"VM.set_affinity OpaqueRef:new OpaqueRef:h2", repository + "cdrom", args};
        QTest::newRow("PV, nothing to install") << pv("eliloader", "rhlike") << none << "" << "" << false << QStringList{args};
        QTest::newRow("PV, installed") << pv("pygrub", "rhlike") << cd << "" << "" << false << QStringList{args};
        QTest::newRow("HVM, same home server") << hvm << network << "http://server" << "OpaqueRef:h1" << false << QStringList();
        QTest::newRow("HVM, no home server") << hvm << cd << "" << "" << true << QStringList{"VM.set_affinity OpaqueRef:new OpaqueRef:NULL"};
        QTest::newRow("HVM, BIOS strings") << hvm << cd << "" << "OpaqueRef:h2" << true << QStringList{"VM.copy_bios_strings OpaqueRef:new OpaqueRef:h2", "VM.set_affinity OpaqueRef:new OpaqueRef:h2"};
    }

    void newVmGetsTheChoicesOfTheWizard()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QVariantMap, source);
        QFETCH(int, method);
        QFETCH(QString, url);
        QFETCH(QString, homeServer);
        QFETCH(bool, copyBiosStrings);
        QFETCH(QStringList, made);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&source](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method == "Async.VM.clone")
                answer = "task:OpaqueRef:new";
            else if (method.startsWith("Async."))
                answer = "task:";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", params.at(1).toString().mid(5)}, {"error_info", QJsonArray()}};
            else if (method == "VM.get_record")
                answer = QJsonObject::fromVariantMap(source);
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:template", source);
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:new", source);

        CreateVMAction action(&connection, "OpaqueRef:template", "new", "", CreateVMAction::InstallMethod(method), "", "", url, CreateVMAction::BootMode::Auto,
                              homeServer, 0, 0, 0, 0, 0, 0, {}, {}, false, false, {}, false, nullptr, nullptr, nullptr, copyBiosStrings);
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 10000);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QVERIFY2(!action.HasError(), qPrintable(action.GetErrorMessage()));

        QStringList calls;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QString name = request.value("method").toString();
            if (!QStringList({"VM.set_affinity", "VM.copy_bios_strings", "VM.set_PV_args", "VM.add_to_other_config"}).contains(name))
                continue;
            QStringList call{name};
            const QJsonArray params = request.value("params").toArray();
            for (int i = 1; i < params.size(); ++i)
                call << params.at(i).toString();
            calls << call.join(' ');
        }
        QCOMPARE(calls, made);
    }

    void cancellingStopsAtTheNextStep_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<QString>("during"); // The call that is being made when the user cancels
        QTest::addColumn<QString>("task"); // How the server ends a task that was cancelled
        QTest::addColumn<int>("state");
        QTest::addColumn<QStringList>("made"); // Of the calls that matter
        const int completed = AsyncOperation::Completed, cancelled = AsyncOperation::Cancelled, failed = AsyncOperation::Failed;
        QTest::newRow("delete VM") << "delete" << "VM.destroy OpaqueRef:snapshot" << "success" << cancelled << QStringList{"VM.destroy OpaqueRef:snapshot"};
        QTest::newRow("delete VM, too late") << "delete" << "VM.destroy OpaqueRef:vm" << "success" << completed
            << QStringList{"VM.destroy OpaqueRef:snapshot", "VM.destroy OpaqueRef:vm", "VDI.destroy OpaqueRef:suspended"};
        QTest::newRow("new VM") << "new" << "Async.VM.provision OpaqueRef:new" << "cancelled" << cancelled
            << QStringList{"Async.VM.clone OpaqueRef:vm", "Async.VM.provision OpaqueRef:new", "task.cancel", "VM.destroy OpaqueRef:new"};
        QTest::newRow("new VM, server goes on") << "new" << "Async.VM.provision OpaqueRef:new" << "success" << cancelled
            << QStringList{"Async.VM.clone OpaqueRef:vm", "Async.VM.provision OpaqueRef:new", "task.cancel", "VM.destroy OpaqueRef:new"};
        QTest::newRow("new VM, too late") << "new" << "VTPM.create OpaqueRef:new" << "success" << completed
            << QStringList{"Async.VM.clone OpaqueRef:vm", "Async.VM.provision OpaqueRef:new", "VTPM.create OpaqueRef:new"};
        QTest::newRow("start VMs") << "start" << "Async.VM.start OpaqueRef:vm" << "success" << cancelled << QStringList{"Async.VM.start OpaqueRef:vm", "task.cancel"};
        QTest::newRow("clone") << "clone" << "Async.VM.clone OpaqueRef:vm" << "cancelled" << cancelled << QStringList{"Async.VM.clone OpaqueRef:vm", "task.cancel"};
        QTest::newRow("clone, server goes on") << "clone" << "Async.VM.clone OpaqueRef:vm" << "success" << completed << QStringList{"Async.VM.clone OpaqueRef:vm", "task.cancel"};
        QTest::newRow("clone fails") << "clone" << "Async.VM.clone OpaqueRef:vm" << "failure" << failed << QStringList{"Async.VM.clone OpaqueRef:vm", "task.cancel"};
    }

    void cancellingStopsAtTheNextStep()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, what);
        QFETCH(QString, during);
        QFETCH(QString, task);
        QFETCH(int, state);
        QFETCH(QStringList, made);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        QMutex mutex;
        QStringList calls;
        QSemaphore reached, mayGoOn;
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            answer = "";
            if (method == "session.login_with_password")
                return false;
            const QString ref = params.at(1).toString();
            const QString call = method == "task.cancel" ? method : method + " " + ref;
            bool wasCancelled = false;
            {
                const QMutexLocker locker(&mutex);
                if (method == "task.cancel" || method == "VTPM.create" || method == "VM.destroy" || method == "VDI.destroy" || method.startsWith("Async."))
                    calls.append(call);
                wasCancelled = calls.contains("task.cancel");
            }
            if (method == "Async.VM.clone")
                answer = "task:OpaqueRef:new";
            else if (method.startsWith("Async."))
                answer = "task:";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", wasCancelled ? task : "success"}, {"progress", 1.0}, {"result", ref.mid(5)}, {"error_info", QJsonArray{"SR_FULL", "1", "2"}}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"HVM_boot_policy", "BIOS order"}, {"suspend_VDI", ref == "OpaqueRef:vm" ? "OpaqueRef:suspended" : ""}};
            if (call == during)
            {
                reached.release();
                mayGoOn.tryAcquire(1, 10000);
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        for (const QString& name : {"vm", "other", "new", "snapshot"})
            cache->Update(XenObjectType::VM, "OpaqueRef:" + name, QVariantMap{{"name_label", name}, {"power_state", "Halted"}});
        const auto vm = cache->ResolveObject<VM>("OpaqueRef:vm");

        std::unique_ptr<AsyncOperation> action;
        if (what == "delete")
            action.reset(new VMDestroyAction(vm, QStringList(), QStringList{"OpaqueRef:snapshot"}));
        else if (what == "new")
            action.reset(new CreateVMAction(&connection, "OpaqueRef:vm", "new", "", CreateVMAction::InstallMethod::Network, "", "", "",
                                            CreateVMAction::BootMode::Auto, "", 0, 0, 0, 0, 0, 0, {}, {}, true, true, {}, false));
        else if (what == "start")
            action.reset(new ResumeAndStartVMsAction(&connection, QSharedPointer<Host>(), {}, {vm, cache->ResolveObject<VM>("OpaqueRef:other")}, {}, {}));
        else
            action.reset(new VMCloneAction(vm, "new", ""));
        action->RunAsync();
        const bool wasReached = QTest::qWaitFor([&reached]() { return reached.tryAcquire(); }, 10000);
        action->Cancel();
        const AsyncOperation::OperationState whileRunning = action->GetState();
        mayGoOn.release();
        QTRY_VERIFY_WITH_TIMEOUT(action->GetState() > AsyncOperation::Running, 10000);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QTest::qWait(50); // A new VM is started from this thread
        QVERIFY(wasReached);
        QCOMPARE(whileRunning, AsyncOperation::Running);
        QCOMPARE(int(action->GetState()), state);
        QCOMPARE(action->HasError(), state == AsyncOperation::Failed);
        const QMutexLocker locker(&mutex);
        QCOMPARE(calls, made);
    }

    void poolIsCreated_data()
    {
        QTest::addColumn<bool>("cancel"); // While the first member joins
        QTest::addColumn<QString>("task"); // How the member ends the task after that
        QTest::addColumn<int>("state");
        QTest::addColumn<QStringList>("calls");
        QTest::addColumn<int>("connectionsLeft");
        QTest::addColumn<QStringList>("passwords"); // What the user enters if the coordinator is in a domain; the first member is not
        const QStringList none;
        QTest::newRow("domain") << false << "" << int(AsyncOperation::Completed) << QStringList{"domain 1", "join 1", "join 2"} << 0 << QStringList{"right"};
        QTest::newRow("domain, wrong password") << false << "" << int(AsyncOperation::Completed) << QStringList{"refused 1", "domain 1", "join 1", "join 2"} << 0
            << QStringList{"wrong", "right"};
        QTest::newRow("domain, user cancels") << false << "" << int(AsyncOperation::Cancelled) << QStringList{"refused 1"} << 2 << QStringList{"wrong", ""};
        QTest::newRow("two members") << false << "" << int(AsyncOperation::Completed) << QStringList{"join 1", "join 2"} << 0 << none;
        QTest::newRow("task can't be removed") << false << "gone" << int(AsyncOperation::Completed) << QStringList{"join 1", "join 2"} << 0 << none;
        QTest::newRow("cancelled") << true << "cancelled" << int(AsyncOperation::Cancelled) << QStringList{"join 1", "cancel 1"} << 2 << none;
        QTest::newRow("cancelled, joins anyway") << true << "success" << int(AsyncOperation::Cancelled) << QStringList{"join 1", "cancel 1"} << 1 << none;
    }

    void poolIsCreated()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, cancel);
        QFETCH(QString, task);
        QFETCH(int, state);
        QFETCH(QStringList, calls);
        QFETCH(int, connectionsLeft);
        QFETCH(QStringList, passwords);
        const bool domain = !passwords.isEmpty();

        // The coordinator, 0, and two members, each with a server of its own
        QMutex mutex;
        QStringList made, cleared;
        QSemaphore reached, mayGoOn;
        std::vector<std::unique_ptr<TransportTestServer>> servers;
        std::vector<std::unique_ptr<XenAPI::Session>> sessions;
        QList<QPointer<XenConnection>> connections;
        QList<QSharedPointer<Host>> hosts;
        const auto cleanUp = qScopeGuard([&connections]()
        {
            for (const QPointer<XenConnection>& connection : std::as_const(connections))
            {
                if (!connection)
                    continue;
                connection->SetSession(nullptr);
                Xen::ConnectionsManager::instance()->RemoveConnection(connection);
                delete connection;
            }
        });
        for (int i = 0; i < 3; ++i)
        {
            const QString number = QString::number(i);
            servers.push_back(std::make_unique<TransportTestServer>(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                QFINDTESTDATA("transport-testdata/server-key.pem"), QVector<TransportTestServer::Reply>{TransportTestServer::Login}));
            servers.back()->setKeepAlive();
            servers.back()->setHandler([&, number](const QString& method, const QJsonArray& params, QJsonValue& answer)
            {
                answer = "";
                if (method == "session.login_with_password")
                    return false;
                bool wasCancelled = false;
                {
                    const QMutexLocker locker(&mutex);
                    if (method == "pool.enable_external_auth")
                    {
                        const bool right = params.at(2).toObject() == QJsonObject{{"domain", "example.com"}, {"user", "admin"}, {"pass", "right"}};
                        made.append((right ? "domain " : "refused ") + number);
                        if (!right)
                            answer = QJsonObject{{"api_error", QJsonArray{"POOL_AUTH_ENABLE_FAILED_WRONG_CREDENTIALS", "OpaqueRef:host" + number, "no"}}};
                    }
                    if (method.startsWith("pool.set_") && method.endsWith("_SR") && number == "0" && params.at(2).toString() == XENOBJECT_NULL)
                        cleared.append(method);
                    if (method == "Async.pool.join")
                        made.append((params.at(3).toString() == "changed" ? "join " : "old password ") + number);
                    else if (method == "task.cancel")
                        made.append("cancel " + number);
                    wasCancelled = made.contains("cancel " + number);
                }
                if (method == "Async.pool.join")
                {
                    answer = "OpaqueRef:task";
                    if (cancel)
                    {
                        reached.release();
                        mayGoOn.tryAcquire(1, 10000);
                    }
                } else if (method == "task.get_record")
                    answer = QJsonObject{{"status", wasCancelled ? task : "success"}, {"progress", 1.0}};
                else if (method == "task.destroy" && task == "gone") // The server has joined and reset its database
                    answer = QJsonObject{{"api_error", QJsonArray{"SESSION_INVALID", "OpaqueRef:session"}}};
                return true;
            });
            const int port = servers.back()->startListening();
            QVERIFY(port > 0);
            auto* connection = new XenConnection();
            connections.append(connection);
            Xen::ConnectionsManager::instance()->AddConnection(connection);
            QVERIFY(connection->ConnectToHost("127.0.0.1", port, "test", "test"));
            QTRY_VERIFY_WITH_TIMEOUT(connection->IsTransportConnected() && connection->IsConnected(), 5000);
            sessions.push_back(std::make_unique<XenAPI::Session>(connection));
            QVERIFY(sessions.back()->Login("test", "test"));
            sessions.back()->SetOwnsSessionToken(false);
            connection->SetSession(sessions.back().get());
            const QString host = "OpaqueRef:host" + number;
            connection->GetCache()->Update(XenObjectType::Pool, "OpaqueRef:pool" + number, QVariantMap{{"master", host}, {"default_SR", "OpaqueRef:local"}});
            connection->GetCache()->Update(XenObjectType::SR, "OpaqueRef:local", QVariantMap{{"shared", false}});
            connection->GetCache()->Update(XenObjectType::Host, host, QVariantMap{{"name_label", "host" + number},
                {"external_auth_type", domain && i != 1 ? "AD" : ""}, {"external_auth_service_name", domain && i != 1 ? "example.com" : ""}});
            hosts.append(connection->GetCache()->ResolveObject<Host>(host));
        }

        connections[0]->SetPassword("changed"); // Since the login

        CreatePoolAction action(connections[0], hosts[0], {connections[1], connections[2]}, {hosts[1], hosts[2]}, "pool", "");
        action.SetAdCredentialsPrompt([&passwords](const QString& name, QString* user, QString* password)
        {
            if (name != "example.com" || passwords.isEmpty() || passwords.first().isEmpty())
                return false;
            *user = "admin";
            *password = passwords.takeFirst();
            return true;
        });
        action.RunAsync();
        if (cancel)
        {
            const bool wasReached = QTest::qWaitFor([&reached]() { return reached.tryAcquire(); }, 10000);
            action.Cancel();
            mayGoOn.release();
            QVERIFY(wasReached);
        }
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(QThreadPool::globalInstance()->waitForDone(100), 10000); // It may need this thread
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const QMutexLocker locker(&mutex);
        QCOMPARE(made, calls);
        // New VMs must not go to the local storage of the coordinator
        QCOMPARE(cleared, calls.contains("join 1") ? QStringList({"pool.set_default_SR", "pool.set_crash_dump_SR", "pool.set_suspend_image_SR"}) : QStringList());
        QCOMPARE(int(action.GetState()), state);
        QCOMPARE(int(!connections[1].isNull()) + int(!connections[2].isNull()), connectionsLeft);
    }

    void hostIsAddedToPool_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<QString>("expected");
        QTest::newRow("known") << "10.0.0.5" << "10.0.0.5";
        QTest::newRow("unknown") << QString() << "127.0.0.1";
    }

    void hostIsAddedToPool()
    {
        QFETCH(QString, address);
        QFETCH(QString, expected);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login, TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            answer = "";
            if (method == "Async.pool.join")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection pool, host;
        for (XenConnection* connection : {&pool, &host})
        {
            QVERIFY(connection->ConnectToHost("127.0.0.1", port, "root", "at login"));
            QTRY_VERIFY_WITH_TIMEOUT(connection->IsTransportConnected() && connection->IsConnected(), 5000);
        }
        XenAPI::Session poolSession(&pool), hostSession(&host);
        for (XenAPI::Session* session : {&poolSession, &hostSession})
        {
            QVERIFY(session->Login("root", "at login"));
            session->SetOwnsSessionToken(false);
        }
        pool.SetSession(&poolSession);
        host.SetSession(&hostSession);
        const auto noSession = qScopeGuard([&]() { pool.SetSession(nullptr); host.SetSession(nullptr); });
        pool.GetCache()->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"master", "OpaqueRef:h"}, {"default_SR", "OpaqueRef:local"}});
        pool.GetCache()->Update(XenObjectType::SR, "OpaqueRef:local", QVariantMap{{"shared", false}});
        pool.GetCache()->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"address", address}});
        pool.SetPassword("changed");

        AddHostToPoolAction action(&pool, &host, QSharedPointer<Host>(), false);
        action.RunSync(&hostSession);
        QVERIFY2(!action.HasError(), qPrintable(action.GetErrorMessage()));
        QStringList calls;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QJsonArray params = request.value("params").toArray();
            const QString method = request.value("method").toString();
            if (method == "Async.pool.join")
                calls << params.at(1).toString() + "/" + params.at(2).toString() + "/" + params.at(3).toString();
            else if (method.startsWith("pool.set_"))
                calls << method + " " + params.at(1).toString() + " " + params.at(2).toString();
        }
        QCOMPARE(calls, QStringList({expected + "/root/changed", "pool.set_default_SR OpaqueRef:pool OpaqueRef:NULL",
                                     "pool.set_crash_dump_SR OpaqueRef:pool OpaqueRef:NULL",
                                     "pool.set_suspend_image_SR OpaqueRef:pool OpaqueRef:NULL"}));
    }

    void protectedVmStart_data()
    {
        QTest::addColumn<bool>("haEnabled");
        QTest::addColumn<QString>("priority");
        QTest::addColumn<int>("agilityReply");
        QTest::addColumn<bool>("accept");
        QTest::addColumn<bool>("clearFails");
        QTest::addColumn<bool>("isStart");
        QTest::newRow("confirm-start") << true << QString("restart") << int(TransportTestServer::AgilityFailure) << true << false << true;
        QTest::newRow("confirm-resume") << true << QString("restart") << int(TransportTestServer::AgilityFailure) << true << false << false;
        QTest::newRow("cancel") << true << QString("restart") << int(TransportTestServer::AgilityFailure) << false << false << true;
        QTest::newRow("clear-fails") << true << QString("restart") << int(TransportTestServer::AgilityFailure) << true << true << true;
        QTest::newRow("agile") << true << QString("restart") << int(TransportTestServer::Close) << true << false << true;
        QTest::newRow("transport-error-is-not-non-agility") << true << QString("restart") << int(TransportTestServer::Truncated) << true << false << true;
        QTest::newRow("permission-error-is-not-non-agility") << true << QString("restart") << int(TransportTestServer::PermissionFailure) << true << false << true;
        QTest::newRow("ha-disabled") << false << QString("restart") << int(TransportTestServer::AgilityFailure) << true << false << true;
        QTest::newRow("best-effort") << true << QString("best-effort") << int(TransportTestServer::AgilityFailure) << true << false << true;
    }

    void protectedVmStart()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, haEnabled);
        QFETCH(QString, priority);
        QFETCH(int, agilityReply);
        QFETCH(bool, accept);
        QFETCH(bool, clearFails);
        QFETCH(bool, isStart);
        const bool checksAgility = haEnabled && priority == "restart";
        const bool prompts = checksAgility && agilityReply == TransportTestServer::AgilityFailure;
        QVector<TransportTestServer::Reply> replies{TransportTestServer::Login};
        if (checksAgility)
            replies.append(TransportTestServer::Reply(agilityReply));
        if (prompts && accept)
            replies.append(clearFails ? TransportTestServer::ApiFailure : TransportTestServer::Close);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), replies);
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:test-pool", QVariantMap{{"ha_enabled", haEnabled}});
        cache->Update(XenObjectType::VM, "OpaqueRef:test-vm",
                      QVariantMap{{"name_label", "HA VM"}, {"power_state", isStart ? "Halted" : "Suspended"},
                                  {"ha_restart_priority", priority}});
        const auto vm = cache->ResolveObject<VM>("OpaqueRef:test-vm");
        bool warned = false;
        bool correctMode = false;
        HaTestStartAction action(vm, [&](QSharedPointer<VM> warnedVm, bool start) {
            warned = true;
            correctMode = warnedVm == vm && start == isStart;
            if (!accept)
                throw VMStartAbstractAction::CancelledByUser();
        }, isStart);
        action.RunSync(&session);
        QCOMPARE(warned, prompts);
        if (prompts)
            QVERIFY(correctMode);
        const bool cancelled = prompts && !accept;
        const bool failed = (checksAgility && agilityReply != TransportTestServer::Close && !prompts) || (prompts && accept && clearFails);
        QCOMPARE(action.GetState(), cancelled ? AsyncOperation::Cancelled : failed ? AsyncOperation::Failed : AsyncOperation::Completed);
        QCOMPARE(action.performed, !cancelled && !failed);

        int clears = 0;
        for (const QJsonObject& request : server.recordedRequests())
        {
            if (request.value("method").toString() == "VM.set_ha_restart_priority")
            {
                ++clears;
                const QJsonArray params = request.value("params").toArray();
                QCOMPARE(params.at(0).toString(), session.GetSessionID());
                QCOMPARE(params.at(1).toString(), vm->OpaqueRef());
                QCOMPARE(params.at(2).toString(), QString());
            }
        }
        QCOMPARE(clears, prompts && accept ? 1 : 0);
    }

    void jsonRpcStrictValidation()
    {
        using Xen::JsonRpcClient;
        QVERIFY(JsonRpcClient::parseJsonRpcResponseOrThrow(R"({"jsonrpc":"2.0","result":null,"id":1})").isNull());
        QCOMPARE(JsonRpcClient::parseJsonRpcResponseOrThrow(R"({"jsonrpc":"2.0","result":false,"id":1})").toBool(), false);
        for (const QByteArray& invalid : {QByteArray(), QByteArray("not JSON"), QByteArray("{}"),
             QByteArray(R"({"jsonrpc":"2.0","id":1})")})
        {
            QVERIFY_EXCEPTION_THROWN(JsonRpcClient::parseJsonRpcResponseOrThrow(invalid), std::runtime_error);
        }
        try
        {
            JsonRpcClient::parseJsonRpcResponseOrThrow(R"({"jsonrpc":"2.0","error":{"code":1,"message":"HOST_NOT_ENOUGH_FREE_MEMORY","data":["1024","512"]},"id":1})");
            QFAIL("API rejection was accepted");
        } catch (const Failure& failure)
        {
            QCOMPARE(failure.errorCode(), QString("HOST_NOT_ENOUGH_FREE_MEMORY"));
            QCOMPARE(failure.errorDescription().size(), 3);
            QCOMPARE(QString::fromUtf8(failure.what()), failure.message());
        }
    }

    void transportReconnectsBeforeNextRequest_data()
    {
        QTest::addColumn<int>("reply");
        QTest::newRow("announced-close") << int(TransportTestServer::Close);
        QTest::newRow("idle-peer-close") << int(TransportTestServer::PeerClose);
        QTest::newRow("chunked-close") << int(TransportTestServer::Chunked);
    }

    void transportReconnectsBeforeNextRequest()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, reply);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   {TransportTestServer::Reply(reply), TransportTestServer::Close});
        const int port = server.startListening();
        QVERIFY(port > 0);
        Xen::ConnectionWorker worker("127.0.0.1", port);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.IsTransportConnected(), 5000);
        const QByteArray request = Xen::JsonRpcClient::buildJsonRpcCall("VM.assert_can_boot_here", {}, 1);
        for (int i = 0; i < 2; ++i)
        {
            const int id = worker.QueueRequest(request, false);
            const QByteArray response = worker.WaitForResponse(id, 5000);
            QVERIFY(Xen::JsonRpcClient::parseJsonRpcResponseOrThrow(response).isNull());
            // Let the peer's close arrive before the next request.
            QTest::qWait(50);
        }
        QCOMPARE(server.requests(), 2);
        QCOMPARE(server.connections(), 2);
    }

    void transportFailureDoesNotReplayMutation_data()
    {
        QTest::addColumn<int>("reply");
        QTest::newRow("truncated-body") << int(TransportTestServer::Truncated);
        QTest::newRow("invalid-json") << int(TransportTestServer::Malformed);
        QTest::newRow("http-error") << int(TransportTestServer::HttpError);
    }

    void transportFailureDoesNotReplayMutation()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, reply);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   {TransportTestServer::Reply(reply), TransportTestServer::Close});
        const int port = server.startListening();
        QVERIFY(port > 0);
        Xen::ConnectionWorker worker("127.0.0.1", port);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.IsTransportConnected(), 5000);
        const QByteArray mutation = Xen::JsonRpcClient::buildJsonRpcCall("VM.start", {}, 1);
        const QByteArray failed = worker.WaitForResponse(worker.QueueRequest(mutation, false), 5000);
        const QJsonObject error = QJsonDocument::fromJson(failed).object().value("error").toObject();
        QCOMPARE(error.value("message").toString(), QString("TRANSPORT_ERROR"));
        QVERIFY(error.value("data").toArray().first().toString().contains("outcome is unknown"));
        QVERIFY_EXCEPTION_THROWN(Xen::JsonRpcClient::parseJsonRpcResponseOrThrow(failed), Failure);
        QVERIFY(!worker.IsTransportConnected());
        QCOMPARE(server.requests(), 1);

        const QByteArray read = Xen::JsonRpcClient::buildJsonRpcCall("VM.get_record", {}, 2);
        const QByteArray response = worker.WaitForResponse(worker.QueueRequest(read, false), 5000);
        QVERIFY(Xen::JsonRpcClient::parseJsonRpcResponseOrThrow(response).isNull());
        QCOMPARE(server.requests(), 2);
        QCOMPARE(server.connections(), 2);
    }

    void transportPreservesApiFailure()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   {TransportTestServer::ApiFailure, TransportTestServer::Close});
        const int port = server.startListening();
        QVERIFY(port > 0);
        Xen::ConnectionWorker worker("127.0.0.1", port);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.IsTransportConnected(), 5000);
        const QByteArray request = Xen::JsonRpcClient::buildJsonRpcCall("VM.assert_can_boot_here", {}, 1);
        const QByteArray response = worker.WaitForResponse(worker.QueueRequest(request, false), 5000);
        QCOMPARE(QJsonDocument::fromJson(response).object().value("error").toObject().value("message").toString(),
                 QString("HOST_NOT_ENOUGH_FREE_MEMORY"));
        QVERIFY(worker.IsTransportConnected());
        const QByteArray next = worker.WaitForResponse(worker.QueueRequest(request, false), 5000);
        QVERIFY(Xen::JsonRpcClient::parseJsonRpcResponseOrThrow(next).isNull());
        QCOMPARE(server.connections(), 1);
    }

    void timedOutQueuedRequestIsNeverSent()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Close});
        const int port = server.startListening();
        QVERIFY(port > 0);
        Xen::ConnectionWorker worker("127.0.0.1", port);
        const QByteArray request = Xen::JsonRpcClient::buildJsonRpcCall("VM.start", {}, 1);
        const QByteArray cancelled = worker.WaitForResponse(worker.QueueRequest(request, false), 1);
        QVERIFY(cancelled.contains("Request was not sent"));
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.IsTransportConnected(), 5000);
        const QByteArray response = worker.WaitForResponse(worker.QueueRequest(request, false), 5000);
        QVERIFY(Xen::JsonRpcClient::parseJsonRpcResponseOrThrow(response).isNull());
        QCOMPARE(server.requests(), 1);
    }

    void connectionManagerWaitsForLogicalReadiness()
    {
        XenConnection connection;
        auto* manager = Xen::ConnectionsManager::instance();
        manager->AddConnection(&connection);
        QSignalSpy ready(manager, &Xen::ConnectionsManager::connectionStateChanged);

        // Simulate transport establishment without login/cache completion.
        const bool established = QMetaObject::invokeMethod(&connection, "onWorkerEstablished", Qt::DirectConnection);
        const int beforeLogin = ready.count();
        connection.ConnectionResult(true, QString());
        const int afterLogin = ready.count();
        connection.EndConnect();
        manager->RemoveConnection(&connection);

        QVERIFY(established);
        QCOMPARE(beforeLogin, 0);
        QCOMPARE(afterLogin, 1);
    }

    void requestsAreSentWithoutDelay()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {});
        server.setKeepAlive();
        const int port = server.startListening();
        QVERIFY(port > 0);
        Xen::ConnectionWorker worker("127.0.0.1", port);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(worker.IsTransportConnected(), 5000);

        // Requests that follow one another used to wait for the worker to look at its queue, up to 100 ms each
        QElapsedTimer timer;
        timer.start();
        const int count = 30;
        for (int i = 0; i < count; ++i)
        {
            const QByteArray response = worker.WaitForResponse(worker.QueueRequest(R"({"jsonrpc":"2.0","id":1,"method":"test","params":[]})", false), 5000);
            QVERIFY(!response.contains("TRANSPORT_ERROR"));
        }
        const qint64 elapsed = timer.elapsed();
        QVERIFY2(elapsed < count * 40, qPrintable(QString("%1 requests took %2 ms").arg(count).arg(elapsed)));

        // Several callers at once: everyone hears about their own request
        std::atomic_int answered{0};
        QList<QThread*> callers;
        for (int i = 0; i < 8; ++i)
        {
            callers.append(QThread::create([&worker, &answered]()
            {
                for (int j = 0; j < 20; ++j)
                {
                    if (!worker.WaitForResponse(worker.QueueRequest(R"({"jsonrpc":"2.0","id":1,"method":"test","params":[]})", false), 5000).contains("TRANSPORT_ERROR"))
                        ++answered;
                }
            }));
            callers.last()->start();
        }
        for (QThread* caller : std::as_const(callers))
        {
            QVERIFY(caller->wait(20000));
            delete caller;
        }
        QCOMPARE(answered.load(), 160);

        // An idle worker stops when it is told to, also right after it was started
        QTest::qWait(50);
        worker.RequestStop();
        QVERIFY(worker.wait(1000));
        for (int i = 0; i < 20; ++i)
        {
            Xen::ConnectionWorker shortLived("127.0.0.1", port);
            shortLived.start();
            QThread::msleep(i);
            shortLived.RequestStop();
            QVERIFY(shortLived.wait(3000));
        }
    }

    void duplicateSessionClosesItsConnection()
    {
        // After the login the server answers everything with a null result
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);

        XenAPI::Session* duplicate = XenAPI::Session::DuplicateSession(&session);
        QVERIFY(duplicate);
        QPointer<XenConnection> transport(duplicate->GetConnection());
        QVERIFY(transport);
        QVERIFY(transport != &connection);

        delete duplicate;
        QVERIFY(transport.isNull());
        QVERIFY(session.IsLoggedIn());
        QCOMPARE(session.GetConnection(), &connection);
    }

    void historyRecordsEveryActionUnlessSuppressed()
    {
        OperationManager* manager = OperationManager::instance();
        const auto noWork = [](DelegatedAsyncOperation*) {};
        const int before = manager->GetRecords().size();

        // A new action often gets the address of one that was just deleted
        for (int i = 0; i < 20; ++i)
            delete new DelegatedAsyncOperation(nullptr, "Shown", "", noWork);
        QCOMPARE(int(manager->GetRecords().size()), before + 20);

        for (int i = 0; i < 20; ++i)
            delete new DelegatedAsyncOperation(nullptr, "Suppressed", "", true, noWork);
        QCOMPARE(int(manager->GetRecords().size()), before + 20);

        DelegatedAsyncOperation action(nullptr, "Registered twice", "", noWork);
        manager->RegisterOperation(&action);
        QCOMPARE(int(manager->GetRecords().size()), before + 21);
    }

    void groupsEndWhateverTheirMembersDo()
    {
        std::atomic_int ran{0};
        const auto member = [](const QString& title, const std::function<void(DelegatedAsyncOperation*)>& work)
        {
            return new DelegatedAsyncOperation(title, "", work);
        };
        const auto succeed = [&ran](DelegatedAsyncOperation*) { ++ran; };
        const auto fail = [&ran](DelegatedAsyncOperation* self) { ++ran; throw std::runtime_error(self->GetTitle().toStdString()); };
        const auto cancel = [&ran](DelegatedAsyncOperation*) { ++ran; throw AsyncOperation::CancelledException(); };
        const auto run = [](MultipleAction& group)
        {
            group.RunAsync();
            const bool ended = QTest::qWaitFor([&group]() { return group.GetState() > AsyncOperation::Running; }, 5000);
            if (!ended)
                qFatal("The group did not end");
            // Its thread has to be done with it before it is deleted
            QThreadPool::globalInstance()->waitForDone(5000);
        };

        for (bool parallel : {false, true})
        {
            const auto group = [parallel](const QList<AsyncOperation*>& members, int workers)
            {
                return std::unique_ptr<MultipleAction>(parallel
                    ? new ParallelAction("Group", "", "Done", members, nullptr, true, false, workers)
                    : new MultipleAction(nullptr, "Group", "", "Done", members, true));
            };
            ran = 0;

            const auto succeeds = group({member("a", succeed), member("b", succeed), member("c", succeed)}, 2);
            run(*succeeds);
            QCOMPARE(succeeds->GetState(), AsyncOperation::Completed);
            QCOMPARE(succeeds->GetDescription(), QString("Done"));
            QCOMPARE(ran.load(), 3);

            const auto noWorkers = group({member("a", succeed), member("b", succeed)}, 0); // Uses one all the same
            run(*noWorkers);
            QCOMPARE(noWorkers->GetState(), AsyncOperation::Completed);
            QCOMPARE(ran.load(), 5);
            ran = 3;

            const auto oneFails = group({member("a", succeed), member("b", fail), member("c", succeed)}, 2);
            run(*oneFails);
            QCOMPARE(oneFails->GetState(), AsyncOperation::Failed);
            QCOMPARE(oneFails->GetErrorMessage(), QString("b"));
            QVERIFY(oneFails->GetDescription() != "Done");
            QTRY_COMPARE(ran.load(), 6);

            // The group ends when all its members have, not with the first error
            int ranAtEnd = 0;
            const auto endsLast = group({member("a", fail), member("b", succeed), member("c", succeed)}, 1);
            connect(endsLast.get(), &AsyncOperation::ended, endsLast.get(), [&ranAtEnd, &ran]() { ranAtEnd = ran; }, Qt::DirectConnection);
            run(*endsLast);
            QCOMPARE(ranAtEnd, 9);
            ran = 6;

            const auto twoFail = group({member("a", fail), member("b", fail), member("c", succeed)}, 25);
            run(*twoFail);
            QCOMPARE(twoFail->GetState(), AsyncOperation::Failed);
            QTRY_COMPARE(twoFail->GetErrorMessage(), QString("Some errors were encountered during the operation"));
            QTRY_COMPARE(ran.load(), 9);

            const auto memberCancelled = group({member("a", cancel), member("b", succeed)}, 1);
            run(*memberCancelled);
            QCOMPARE(memberCancelled->GetState(), AsyncOperation::Completed);
            QCOMPARE(ran.load(), 11);

            // Members that have not started are skipped when the group is cancelled
            MultipleAction* running = nullptr;
            const auto cancelGroup = [&](DelegatedAsyncOperation*) { ++ran; running->SetCanCancel(true); running->Cancel(); };
            const auto cancelled = group({member("a", cancelGroup), member("b", succeed), member("c", succeed)}, 1);
            running = cancelled.get();
            run(*cancelled);
            QCOMPARE(cancelled->GetState(), AsyncOperation::Cancelled);
            QTest::qWait(50);
            QCOMPARE(ran.load(), 12);
        }

        // An operation that belongs to a server still needs a session
        DelegatedAsyncOperation orphan(static_cast<XenConnection*>(nullptr), "Orphan", "", true, succeed);
        orphan.RunSync();
        QCOMPARE(orphan.GetState(), AsyncOperation::Failed);
    }

    void launchedOperationsAreDeletedHoweverTheyEnd()
    {
        const auto succeed = [](DelegatedAsyncOperation*) {};
        const auto fail = [](DelegatedAsyncOperation*) { throw std::runtime_error("failed"); };
        const auto cancel = [](DelegatedAsyncOperation*) { throw AsyncOperation::CancelledException(); };
        QList<QPointer<AsyncOperation>> launched;
        const auto launch = [&launched](const QList<AsyncOperation*>& operations, bool parallel)
        {
            for (AsyncOperation* operation : operations)
                launched.append(operation);
            MultipleActionLauncher(operations, "Group", "", "Done", parallel).Run();
        };
        const auto allDeleted = [&launched]()
        {
            return std::all_of(launched.cbegin(), launched.cend(), [](const QPointer<AsyncOperation>& operation) { return operation.isNull(); });
        };

        const int before = OperationManager::instance()->GetRecords().size();
        for (const auto& work : QList<std::function<void(DelegatedAsyncOperation*)>>{succeed, fail, cancel})
        {
            launch({new DelegatedAsyncOperation("alone", "", work)}, true);
            for (bool parallel : {false, true})
                launch({new DelegatedAsyncOperation("a", "", work), new DelegatedAsyncOperation("b", "", succeed)}, parallel);
        }
        QTRY_VERIFY(allDeleted());

        // Those of a server that is no longer connected never run, but they must not look unfinished either
        XenConnection disconnected;
        AsyncOperation::OperationState state = AsyncOperation::NotStarted;
        auto* skipped = new DelegatedAsyncOperation(&disconnected, "skipped", "", succeed);
        connect(skipped, &AsyncOperation::stateChanged, this, [&state](AsyncOperation::OperationState newState) { state = newState; });
        launch({skipped}, true);
        QCOMPARE(state, AsyncOperation::Cancelled);
        QTRY_VERIFY(allDeleted());

        // Neither the operations nor the groups are left
        const QList<OperationManager::OperationRecord*>& records = OperationManager::instance()->GetRecords();
        QVERIFY(records.size() > before);
        QTRY_VERIFY(std::all_of(records.cbegin() + before, records.cend(), [](const OperationManager::OperationRecord* record) { return record->operation.isNull(); }));
    }

    void groupActionHonoursSuppressHistory()
    {
        OperationManager* manager = OperationManager::instance();
        const auto lastTitle = [manager]() { return manager->GetRecords().isEmpty() ? QString() : manager->GetRecords().last()->title; };

        const MultipleAction hidden(nullptr, "Hidden group", "", "", {}, true);
        QVERIFY(lastTitle() != "Hidden group");
        const ParallelAction hiddenParallel("Hidden parallel group", "", "", {}, nullptr, true);
        QVERIFY(lastTitle() != "Hidden parallel group");
        const MultipleAction shown(nullptr, "Shown group", "", "", {}, false);
        QCOMPARE(lastTitle(), QString("Shown group"));
        const ParallelAction shownParallel("Shown parallel group", "", "", {}, nullptr, false);
        QCOMPARE(lastTitle(), QString("Shown parallel group"));
    }

    void historyDropsTheOldestFinishedRecords()
    {
        OperationManager* manager = OperationManager::instance();
        const auto noWork = [](DelegatedAsyncOperation*) {};

        // Not finished, so it has to stay although it is the oldest in the end
        DelegatedAsyncOperation unfinished(nullptr, "Unfinished", "", noWork);
        auto* finished = new DelegatedAsyncOperation(nullptr, "Finished", "", noWork);
        finished->RunSync(nullptr);
        const quint64 finishedId = manager->GetRecords().last()->id;
        QCOMPARE(manager->FindRecord(finishedId)->title, QString("Finished"));

        QList<quint64> removed;
        const auto connection = connect(manager, &OperationManager::recordRemoved, this,
                                        [&removed](OperationManager::OperationRecord* record) { removed.append(record->id); });
        for (int i = 0; i < OperationManager::MaxRecords + 10; ++i)
            delete new DelegatedAsyncOperation(nullptr, QString::number(i), "", noWork);
        disconnect(connection);

        QCOMPARE(int(manager->GetRecords().size()), int(OperationManager::MaxRecords));
        QCOMPARE(manager->GetRecords().last()->title, QString::number(OperationManager::MaxRecords + 9));
        QCOMPARE(manager->GetRecords().first()->title, QString("Unfinished"));
        QVERIFY(removed.contains(finishedId));
        QVERIFY(!manager->FindRecord(finishedId));

        // The operation outlived its record; its signals must not touch the deleted record
        finished->SetTitle("Changed");
        finished->SetDescription("Changed");
        delete finished;
        QCOMPARE(int(manager->GetRecords().size()), int(OperationManager::MaxRecords));
    }

    void historyKnowsWhichRecordsAreFinished()
    {
        OperationManager* manager = OperationManager::instance();
        const auto finished = [manager]() { return manager->GetRecords().last()->IsFinished(); };

        DelegatedAsyncOperation succeeded(nullptr, "Succeeded", "", [&finished](DelegatedAsyncOperation*) { QVERIFY(!finished()); });
        QVERIFY(!finished());
        XenConnection connection;
        XenAPI::Session session(&connection);
        succeeded.RunSync(&session);
        QCOMPARE(manager->GetRecords().last()->state, AsyncOperation::Completed);
        QVERIFY(finished());

        DelegatedAsyncOperation failed(nullptr, "Failed", "", [](DelegatedAsyncOperation*) { throw std::runtime_error("failed"); });
        failed.RunSync(&session);
        QCOMPARE(manager->GetRecords().last()->state, AsyncOperation::Failed);
        QVERIFY(finished());

        DelegatedAsyncOperation cancelled(nullptr, "Cancelled", "", [](DelegatedAsyncOperation*) { throw AsyncOperation::CancelledException(); });
        cancelled.RunSync(&session);
        QCOMPARE(manager->GetRecords().last()->state, AsyncOperation::Cancelled);
        QVERIFY(finished());

        delete new DelegatedAsyncOperation(nullptr, "Never run", "", [](DelegatedAsyncOperation*) {});
        QVERIFY(finished());
    }

    void historyKeepsTheLocationOfFinishedRecords()
    {
        // Like the many actions that set their connection after the base class has registered them
        class LateConnectionAction : public AsyncOperation
        {
            public:
                explicit LateConnectionAction(XenConnection* connection) : AsyncOperation("Late", "")
                {
                    this->m_connection = connection;
                }

            protected:
                void run() override {}
        };

        OperationManager* manager = OperationManager::instance();
        XenConnection* connection = new XenConnection;
        connection->SetHostname("location.example");
        XenAPI::Session* session = new XenAPI::Session(connection);

        delete new DelegatedAsyncOperation(connection, "Early", "", [](DelegatedAsyncOperation*) {});
        const quint64 early = manager->GetRecords().last()->id;

        LateConnectionAction* late = new LateConnectionAction(connection);
        const quint64 ownThread = manager->GetRecords().last()->id;
        QVERIFY(manager->GetRecords().last()->location.isEmpty());
        late->RunSync(session);
        delete late;

        // Gone before this thread hears about it
        QThread* thread = QThread::create([connection, session]() { LateConnectionAction(connection).RunSync(session); });
        thread->start();
        QVERIFY(thread->wait(10000));
        delete thread;
        delete session;
        delete connection;
        QCoreApplication::processEvents();
        const quint64 otherThread = manager->GetRecords().last()->id;
        QVERIFY(otherThread != ownThread);

        for (quint64 id : {early, ownThread, otherThread})
        {
            QVERIFY(manager->FindRecord(id)->operation.isNull());
            QCOMPARE(manager->FindRecord(id)->location, QString("location.example"));
        }
    }

    void historyRecordsActionsOfWorkerThreads()
    {
        OperationManager* manager = OperationManager::instance();
        const quint64 before = manager->GetRecords().isEmpty() ? 0 : manager->GetRecords().last()->id;
        QList<QThread*> changedOn;
        const auto added = connect(manager, &OperationManager::recordAdded, manager,
                                   [&changedOn]() { changedOn.append(QThread::currentThread()); }, Qt::DirectConnection);

        // More than the limit, so records are dropped while other threads add theirs
        QList<QThread*> threads;
        const int perThread = OperationManager::MaxRecords / 2;
        for (int t = 0; t < 4; ++t)
        {
            threads.append(QThread::create([perThread]()
            {
                for (int i = 0; i < perThread; ++i)
                {
                    DelegatedAsyncOperation action(nullptr, "Worker", "", [](DelegatedAsyncOperation*) {});
                    action.SetTitle("Worker, renamed");
                }
            }));
            threads.last()->start();
        }
        QTRY_COMPARE_WITH_TIMEOUT(int(changedOn.size()), 4 * perThread, 20000);
        for (QThread* thread : threads)
        {
            QVERIFY(thread->wait(10000));
            delete thread;
        }
        QCoreApplication::processEvents();
        disconnect(added);

        for (QThread* thread : changedOn)
            QCOMPARE(thread, manager->thread());
        QCOMPARE(int(manager->GetRecords().size()), int(OperationManager::MaxRecords));
        QVERIFY(manager->GetRecords().last()->id > before);
        QCOMPARE(manager->GetRecords().last()->title, QString("Worker, renamed"));
        QVERIFY(manager->GetRecords().last()->operation.isNull());
    }

    void runningActionIsNotDeleted_data()
    {
        QTest::addColumn<bool>("deleteParent");
        QTest::addColumn<bool>("cancel");
        QTest::newRow("delete-later") << false << false;
        QTest::newRow("delete-when-cancelled") << false << true;
        QTest::newRow("delete-parent") << true << false;
    }

    void runningActionIsNotDeleted()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, deleteParent);
        QFETCH(bool, cancel);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);

        const auto state = std::make_shared<BlockingTestAction::State>();
        auto* parent = new QObject();
        QPointer<AsyncOperation> action = new BlockingTestAction(&connection, state, parent);
        connect(action, &AsyncOperation::cancelled, action, &QObject::deleteLater);
        int completed = 0;
        connect(action, &AsyncOperation::completed, this, [&completed]() { ++completed; });
        action->RunAsync();
        QVERIFY(state->started.tryAcquire(1, 10000));

        if (deleteParent)
            delete parent;
        else if (cancel)
            action->Cancel();
        else
            action->deleteLater();
        QTest::qWait(100);
        QVERIFY(action); // Its thread is still using it

        state->mayFinish.release();
        QTRY_VERIFY_WITH_TIMEOUT(action.isNull(), 5000);
        QCOMPARE(state->finished.loadAcquire(), 1);
        QCOMPARE(completed, 0); // Nobody hears from an action after deleting it
        connection.SetSession(nullptr);
        if (!deleteParent)
            delete parent;
    }

    void heartbeatReportsTwoConsecutiveSessionFailures()
    {
        XenConnection connection;
        QVERIFY(QMetaObject::invokeMethod(&connection, "onWorkerEstablished", Qt::DirectConnection));
        // A connected transport without a logged-in session cannot create a probe.
        XenHeartbeat heartbeat(&connection, 15000);
        QSignalSpy lost(&heartbeat, &XenHeartbeat::connectionLost);
        heartbeat.start();
        QVERIFY(heartbeat.isRunning());

        QVERIFY(QMetaObject::invokeMethod(&heartbeat, "performHeartbeat", Qt::DirectConnection));
        QCOMPARE(lost.count(), 0);
        QVERIFY(heartbeat.isRunning());
        QVERIFY(QMetaObject::invokeMethod(&heartbeat, "performHeartbeat", Qt::DirectConnection));
        QCOMPARE(lost.count(), 1);
        QVERIFY(!heartbeat.isRunning());
    }

    void diskActionsUseCachedMetadataWithoutSession()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const QString vdiRef = "OpaqueRef:metadata-vdi";
        const QString sourceSrRef = "OpaqueRef:metadata-source";
        const QString targetSrRef = "OpaqueRef:metadata-target";
        cache->Update(XenObjectType::SR, sourceSrRef, QVariantMap{{"name_label", "Source SR"}});
        cache->Update(XenObjectType::SR, targetSrRef, QVariantMap{{"name_label", "Target SR"}});
        cache->Update(XenObjectType::VDI, vdiRef,
                      QVariantMap{{"name_label", "Cached disk"}, {"SR", sourceSrRef}, {"type", "suspend"}});
        QVERIFY(!connection.GetSession());

        MoveVirtualDiskAction move(&connection, vdiRef, targetSrRef);
        MigrateVirtualDiskAction migrate(&connection, vdiRef, targetSrRef);
        for (const AsyncOperation* action : {static_cast<AsyncOperation*>(&move), static_cast<AsyncOperation*>(&migrate)})
        {
            QVERIFY(action->GetDescription().contains("Cached disk"));
            QVERIFY(action->GetDescription().contains("Source SR"));
            QVERIFY(action->GetDescription().contains("Target SR"));
        }
        QVERIFY(move.GetApiMethodsToRoleCheck().contains("vm.set_suspend_VDI"));
    }

    void iscsiTargetIsParsed()
    {
        const auto parse = [](const QString& text)
        {
            QString host;
            quint16 port = 0;
            return IscsiTarget::Parse(text, host, port) ? QString("%1 %2").arg(host).arg(port) : QString("refused");
        };
        QCOMPARE(parse(" 10.0.0.1 "), QString("10.0.0.1 3260"));
        QCOMPARE(parse("filer:3261"), QString("filer 3261"));
        QCOMPARE(parse("fe80::1"), QString("[fe80::1] 3260"));
        QCOMPARE(parse("[fe80::1]"), QString("[fe80::1] 3260"));
        QCOMPARE(parse("[fe80::1]:3261"), QString("[fe80::1] 3261"));
        for (const QString& text : {"", ":3260", "filer:", "filer:0", "filer:70000", "filer:x", "[]", "[fe80::1]x"})
            QCOMPARE(parse(text), QString("refused"));
    }

    void iscsiScanListsIqnsAndLuns_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("server");
        QTest::addColumn<QString>("iqns");
        QTest::addColumn<QString>("luns");
        const QString iqns = "iqn.a2 10.0.0.2:3261, iqn.a10 [fe80::1]:3260, * 10.0.0.1:3260";
        const QString luns = "-1 scsi-x   -1, 0 scsi-0 LIO s0 1024, 1 scsi-1   -1";
        QTest::newRow("lvm") << "lvmoiscsi" << "good" << iqns << luns;
        QTest::newRow("gfs2") << "gfs2" << "good" << iqns << luns;
        QTest::newRow("lvm-nothing") << "lvmoiscsi" << "nothing" << "No IQNs were found on filer." << "No LUNs were found on filer.";
        QTest::newRow("gfs2-nothing") << "gfs2" << "nothing" << "No IQNs were found on filer." << "No LUNs were found on filer.";
        QTest::newRow("lvm-broken-list") << "lvmoiscsi" << "broken" << "The server 'filer' gave a bad response to the query." << "The server 'filer' gave a bad response to the query.";
        const QString login = "Logging in to the iSCSI target failed. Check your user name and password.";
        QTest::newRow("lvm-other-error") << "lvmoiscsi" << "error" << login << login;
        QTest::newRow("lvm-no-error") << "lvmoiscsi" << "success" << "The server did not list what is on the iSCSI target." << "The server did not list what is on the iSCSI target.";
        QTest::newRow("gfs2-login") << "gfs2" << "error" << "Clustered (gfs2) storage with CHAP authentication is not supported." << "Clustered (gfs2) storage with CHAP authentication is not supported.";
    }

    void iscsiScanListsIqnsAndLuns()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, type);
        QFETCH(QString, server);
        QFETCH(QString, iqns);
        QFETCH(QString, luns);
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([server](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "Async.SR.probe")
            {
                answer = params.at(2).toObject().contains("targetIQN") ? "OpaqueRef:luns" : "OpaqueRef:iqns";
            } else if (method == "task.get_record")
            {
                const bool wantsLuns = params.at(1).toString() == "OpaqueRef:luns";
                QString xml = wantsLuns
                    ? "<?xml version=\"1.0\" ?>\n<iscsi-target>\n<LUN><vendor>LIO </vendor><serial>s0</serial><LUNid> 0 </LUNid><size>1024</size><SCSIid>scsi-0</SCSIid></LUN>"
                      "<LUN><LUNid>1</LUNid><SCSIid>scsi-1</SCSIid></LUN><LUN><SCSIid>scsi-x</SCSIid></LUN><LUN><LUNid>3</LUNid></LUN></iscsi-target>\n"
                    : "\n<?xml version=\"1.0\" ?>\n<iscsi-target-iqns>\n<TGT><Index>0</Index><IPAddress>10.0.0.1</IPAddress><TargetIQN>*</TargetIQN></TGT>"
                      "<TGT><Index>1</Index><IPAddress> fe80::1 </IPAddress><TargetIQN>iqn.a10</TargetIQN></TGT>"
                      "<TGT><Index>2</Index><IPAddress>10.0.0.2</IPAddress><Port>3261</Port><TargetIQN>\n iqn.a2\n</TargetIQN></TGT></iscsi-target-iqns>";
                if (server == "nothing")
                    xml.clear();
                else if (server == "broken")
                    xml.chop(20);
                QJsonArray error{wantsLuns ? "SR_BACKEND_FAILURE_107" : "SR_BACKEND_FAILURE_96", "", "missing", xml};
                if (server == "error")
                    error = QJsonArray{"SR_BACKEND_FAILURE_68", "", "login failed", ""};
                answer = QJsonObject{{"status", server == "success" ? "success" : "failure"}, {"progress", 1.0}, {"result", ""}, {"error_info", error}};
            } else if (method == "SR.probe_ext" && server == "error")
            {
                answer = QJsonObject{{"api_error", QJsonArray{"ISCSILogin", "refused"}}};
            } else if (method == "SR.probe_ext" && server == "nothing")
            {
                answer = QJsonArray();
            } else if (method == "SR.probe_ext" && params.at(2).toObject().contains("targetIQN"))
            {
                const auto lun = [](const QString& scsiId, const QJsonObject& extra) { return QJsonObject{{"configuration", QJsonObject{{"SCSIid", scsiId}}}, {"extra_info", extra}}; };
                answer = QJsonArray{lun("scsi-1", {{"LUNid", "1"}}), lun("scsi-0", {{"LUNid", "0"}, {"vendor", "LIO"}, {"serial", "s0"}, {"size", "1024"}}),
                                    lun("scsi-x", {}), lun("", {{"LUNid", "3"}})};
            } else if (method == "SR.probe_ext")
            {
                const auto target = [](const QString& address, const QString& port, const QString& iqn) { return QJsonObject{{"configuration", QJsonObject{{"target", address}, {"port", port}, {"targetIQN", iqn}}}}; };
                answer = QJsonArray{target("10.0.0.1", "3260", "*"), target("fe80::1", "3260", "iqn.a10"), target("10.0.0.2", "3261", "iqn.a2")};
            } else
            {
                return false;
            }
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        connection.GetCache()->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"master", "OpaqueRef:host"}});

        IscsiTarget target;
        target.host = "filer";
        target.port = 3262;
        target.chapUsername = "user";
        target.chapPassword = "secret";

        IscsiPopulateIqnsAction iqnScan(&connection, target, type);
        iqnScan.RunSync(&session);
        QStringList found;
        for (const IscsiIqnInfo& iqn : iqnScan.GetIqns())
            found << QString("%1 %2:%3").arg(iqn.targetIQN, iqn.ipAddress).arg(iqn.port);
        QCOMPARE(iqnScan.IsCompleted(), server == "good");
        QCOMPARE(iqnScan.IsCompleted() ? found.join(", ") : iqnScan.GetErrorMessage(), iqns);

        IscsiPopulateLunsAction lunScan(&connection, target, "iqn.a2", type);
        lunScan.RunSync(&session);
        found.clear();
        for (const IscsiLunInfo& lun : lunScan.GetLuns())
            found << QString("%1 %2 %3 %4 %5").arg(QString::number(lun.lunId), lun.scsiId, lun.vendor, lun.serial, QString::number(lun.size));
        QCOMPARE(lunScan.IsCompleted(), server == "good");
        QCOMPARE(lunScan.IsCompleted() ? found.join(", ") : lunScan.GetErrorMessage(), luns);

        // A scan must not be able to create anything, and the server only takes strings in a device config
        QList<QJsonObject> configs;
        for (const QJsonObject& request : api.recordedRequests())
        {
            const QString method = request.value("method").toString();
            QVERIFY2(!method.contains("SR.create"), qPrintable(method));
            if (method.contains("SR.probe"))
                configs << request.value("params").toArray().at(2).toObject();
        }
        QCOMPARE(configs.size(), 2);
        QJsonObject expected{{"target", "filer"}, {"port", "3262"}, {"chapuser", "user"}, {"chappassword", "secret"}};
        if (type == "gfs2")
            expected["provider"] = "iscsi";
        QCOMPARE(configs.first(), expected);
        expected["targetIQN"] = "iqn.a2";
        QCOMPARE(configs.last(), expected);
    }

    void gfs2ProbeFindsTheSr_data()
    {
        QTest::addColumn<QStringList>("failure");
        QTest::addColumn<bool>("completed");
        QTest::addColumn<int>("found");
        QTest::newRow("found") << QStringList() << true << 1;
        QTest::newRow("device-not-seen") << QStringList{"SR_BACKEND_FAILURE_1", "DeviceNotFoundException", "3600a"} << true << 0;
        QTest::newRow("failed") << QStringList{"SR_BACKEND_FAILURE_1", "OSError", "timed out"} << false << 0;
    }

    void gfs2ProbeFindsTheSr()
    {
        QFETCH(QStringList, failure);
        QFETCH(bool, completed);
        QFETCH(int, found);
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setHandler([failure](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method != "SR.probe_ext")
                return false;
            if (!failure.isEmpty())
            {
                answer = QJsonObject{{"api_error", QJsonArray::fromStringList(failure)}};
                return true;
            }
            const QJsonObject configuration{{"SCSIid", "3600a"}, {"provider", "hba"}};
            answer = QJsonArray{QJsonObject{{"configuration", configuration}, {"complete", true}, {"sr", QJsonValue()}, {"extra_info", QJsonObject()}},
                                QJsonObject{{"configuration", configuration}, {"complete", true}, {"extra_info", QJsonObject()},
                                            {"sr", QJsonObject{{"uuid", "sr-uuid"}, {"name_label", "Cluster"}, {"total_space", 1024}}}}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        const QSharedPointer<Host> host = connection.GetCache()->ResolveObject<Host>("OpaqueRef:host");

        SrProbeAction action(&connection, host.data(), "gfs2", {{"SCSIid", "3600a"}, {"provider", "hba"}});
        action.RunSync(&session);

        QCOMPARE(action.IsCompleted(), completed);
        QCOMPARE(action.discoveredSRs().size(), found);
        if (found == 0)
            return;
        const QVariantMap sr = action.discoveredSRs().first().toMap();
        QCOMPARE(sr.value("uuid").toString(), QString("sr-uuid"));
        QCOMPARE(sr.value("name_label").toString(), QString("Cluster"));
        QCOMPARE(sr.value("configuration").toMap().value("provider").toString(), QString("hba"));
    }

    void movedDiskReplacesTheOriginal_data()
    {
        QTest::addColumn<QString>("refusedVm");
        QTest::newRow("moved") << QString();
        QTest::newRow("one-vm-refused") << QString("OpaqueRef:vm1");
    }

    void movedDiskReplacesTheOriginal()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, refusedVm);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([refusedVm](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.at(1).toString();
            if (method == "VDI.get_record")
                answer = QJsonObject{{"type", "user"}, {"VBDs", QJsonArray{"OpaqueRef:vbd1", "OpaqueRef:vbd2"}}};
            else if (method == "Async.VDI.copy")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "<value>OpaqueRef:copy</value>"}};
            else if (method == "VBD.get_record")
                answer = QJsonObject{{"VM", ref == "OpaqueRef:vbd1" ? "OpaqueRef:vm1" : "OpaqueRef:vm2"}, {"VDI", "OpaqueRef:disk"},
                                     {"userdevice", "3"}, {"bootable", true}, {"mode", "RW"}, {"type", "Disk"}, {"unpluggable", true},
                                     {"empty", false}, {"other_config", QJsonObject{{"owner", "true"}}}, {"currently_attached", false},
                                     {"qos_algorithm_type", "ionice"}, {"qos_algorithm_params", QJsonObject{{"class", "7"}}}};
            else if (method == "VBD.create" && params.at(1).toObject().value("VM").toString() == refusedVm)
                answer = QJsonObject{{"api_error", QJsonArray{"DEVICE_ALREADY_EXISTS", "3"}}};
            else if (method == "VBD.create")
                answer = "OpaqueRef:new-vbd";
            else
                return false;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VDI, "OpaqueRef:disk", QVariantMap{{"name_label", "Data"}});
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"name_label", "New storage"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm1", QVariantMap{{"name_label", "web"}});

        MoveVirtualDiskAction action(&connection, "OpaqueRef:disk", "OpaqueRef:sr");
        action.RunSync(&session);

        QStringList steps;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QString method = request.value("method").toString();
            const QJsonArray params = request.value("params").toArray();
            if (method == "VBD.create")
            {
                const QJsonObject vbd = params.at(1).toObject();
                steps.append("create " + vbd.value("VM").toString());
                QCOMPARE(vbd.value("VDI").toString(), QString("OpaqueRef:copy"));
                QCOMPARE(vbd.value("userdevice").toString(), QString("3"));
                QCOMPARE(vbd.value("empty"), QJsonValue(false));
                QCOMPARE(vbd.value("qos_algorithm_type"), QJsonValue("ionice"));
                QCOMPARE(vbd.value("qos_algorithm_params"), QJsonValue(QJsonObject{{"class", "7"}}));
                QCOMPARE(vbd.value("other_config"), QJsonValue(QJsonObject{{"owner", "true"}}));
            } else if (method == "VBD.destroy" || method == "VDI.destroy")
                steps.append("destroy " + params.at(1).toString());
        }
        QStringList expected{"destroy OpaqueRef:vbd1", "create OpaqueRef:vm1", "destroy OpaqueRef:vbd2", "create OpaqueRef:vm2"};
        if (refusedVm.isEmpty())
            expected.append("destroy OpaqueRef:disk"); // Only after the copy is in use
        QCOMPARE(steps, expected);
        QCOMPARE(action.HasError(), !refusedVm.isEmpty());
        if (!refusedVm.isEmpty())
        {
            for (const char* text : {"'Data'", "'New storage'", "not deleted", "web: "})
                QVERIFY2(action.GetErrorMessage().contains(text), qPrintable(action.GetErrorMessage()));
        } else
            QVERIFY(action.GetDescription().contains("'Data'"));
    }

    void movedVmUsesTheCopies_data()
    {
        QTest::addColumn<QStringList>("refusedDisks");
        QTest::addColumn<QStringList>("expected");
        const QStringList moved{"destroy OpaqueRef:vbd1", "attach OpaqueRef:copy1", "destroy OpaqueRef:disk1",
                                "destroy OpaqueRef:vbd2", "attach OpaqueRef:copy2", "destroy OpaqueRef:disk2"};
        QTest::newRow("moved") << QStringList() << moved;
        QTest::newRow("copy-refused") << QStringList{"OpaqueRef:copy2"}
                                      << moved.mid(0, 5) + QStringList{"attach OpaqueRef:disk2", "destroy OpaqueRef:copy2"};
        QTest::newRow("both-refused") << QStringList{"OpaqueRef:copy2", "OpaqueRef:disk2"} << moved.mid(0, 5) + QStringList{"attach OpaqueRef:disk2"};
    }

    void movedVmUsesTheCopies()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QStringList, refusedDisks);
        QFETCH(QStringList, expected);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([refusedDisks](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.at(1).toString();
            if (method == "Async.VDI.copy")
                answer = "OpaqueRef:task" + ref.right(1);
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "<value>OpaqueRef:copy" + ref.right(1) + "</value>"}};
            else if (method == "VBD.get_record")
                answer = QJsonObject{{"VM", "OpaqueRef:vm"}, {"VDI", "OpaqueRef:disk" + ref.right(1)}, {"userdevice", ref.right(1)}, {"bootable", true},
                                     {"mode", "RW"}, {"type", "Disk"}, {"unpluggable", true}, {"empty", false}, {"other_config", QJsonObject{{"owner", "true"}}},
                                     {"currently_attached", false}, {"qos_algorithm_type", ""}, {"qos_algorithm_params", QJsonObject()}};
            else if (method == "VBD.create" && refusedDisks.contains(params.at(1).toObject().value("VDI").toString()))
                answer = QJsonObject{{"api_error", QJsonArray{"TEST_REFUSED", "x"}}};
            else if (method == "VBD.create")
                answer = "OpaqueRef:new-vbd";
            else
                return false;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        for (const QString& n : {QString("1"), QString("2")})
        {
            cache->Update(XenObjectType::VDI, "OpaqueRef:disk" + n, QVariantMap{{"name_label", "Data" + n}, {"SR", "OpaqueRef:old"}});
            cache->Update(XenObjectType::VBD, "OpaqueRef:vbd" + n, QVariantMap{{"VM", "OpaqueRef:vm"}, {"VDI", "OpaqueRef:disk" + n},
                                                                               {"other_config", QVariantMap{{"owner", "true"}}}});
        }
        cache->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{{"name_label", "New storage"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "web"}, {"VBDs", QVariantList{"OpaqueRef:vbd1", "OpaqueRef:vbd2"}}});

        VMMoveAction action(cache->ResolveObject<VM>("OpaqueRef:vm"), cache->ResolveObject<SR>("OpaqueRef:sr"), QSharedPointer<Host>());
        action.RunSync(&session);

        QStringList steps;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QString method = request.value("method").toString();
            const QJsonArray params = request.value("params").toArray();
            if (method == "VBD.create")
            {
                const QJsonObject vbd = params.at(1).toObject();
                const QString disk = vbd.value("VDI").toString();
                steps.append("attach " + disk);
                QCOMPARE(vbd.value("userdevice").toString(), disk.right(1));
                for (const char* field : {"VM", "bootable", "mode", "type", "empty", "other_config", "qos_algorithm_type", "qos_algorithm_params"})
                    QVERIFY2(vbd.contains(field), field);
            } else if (method == "VBD.destroy" || method == "VDI.destroy")
                steps.append("destroy " + params.at(1).toString());
        }
        QCOMPARE(steps, expected);
        QCOMPARE(action.HasError(), !refusedDisks.isEmpty());
        if (!refusedDisks.isEmpty())
            QVERIFY2(action.GetErrorMessage().contains("'Data2'"), qPrintable(action.GetErrorMessage()));
    }

    void diskActionMetadataFallsBackToReferences()
    {
        MoveVirtualDiskAction move(nullptr, "missing-vdi", "missing-sr");
        MigrateVirtualDiskAction migrate(nullptr, "missing-vdi", "missing-sr");
        for (const AsyncOperation* action : {static_cast<AsyncOperation*>(&move), static_cast<AsyncOperation*>(&migrate)})
        {
            QVERIFY(action->GetDescription().contains("missing-vdi"));
            QVERIFY(action->GetDescription().contains("missing-sr"));
        }
    }

    // ── cache round-trip ──────────────────────────────────────────────────────
    void loadCacheFromResource_populatesVmData()
    {
        XenCache* cache = LoadCacheFromEventJson(":/testdata/xenapi.json");
        QVERIFY(cache != nullptr);

        const QStringList vmRefs = cache->GetAllRefs(XenObjectType::VM);
        QVERIFY(!vmRefs.isEmpty());

        QSharedPointer<VM> vm = MakeObjectFromDummyCache<VM>(vmRefs.first());
        QVERIFY(!vm.isNull());
        QVERIFY(!vm->GetName().isEmpty());
    }

    // ── IsXvaExportable ───────────────────────────────────────────────────────

    void isXvaExportable_haltedWithExportOp_returnsTrue()
    {
        auto vm = makeVm("ref-1", normalVm("Halted"));
        QVERIFY(vm->IsXvaExportable());
    }

    void isXvaExportable_runningWithExportOp_returnsTrue()
    {
        // XVA export is allowed from any power state as long as "export" is present.
        auto vm = makeVm("ref-2", normalVm("Running"));
        QVERIFY(vm->IsXvaExportable());
    }

    void isXvaExportable_noExportOp_returnsFalse()
    {
        auto vm = makeVm("ref-3", normalVm("Halted", QVariantList{}));
        QVERIFY(!vm->IsXvaExportable());
    }

    void isXvaExportable_template_returnsFalse()
    {
        QVariantMap d = normalVm("Halted");
        d["is_a_template"] = true;
        auto vm = makeVm("ref-4", d);
        QVERIFY(!vm->IsXvaExportable());
    }

    void isXvaExportable_controlDomain_returnsFalse()
    {
        QVariantMap d = normalVm("Running");
        d["is_control_domain"] = true;
        auto vm = makeVm("ref-5", d);
        QVERIFY(!vm->IsXvaExportable());
    }

    // snapshot: is_a_template=true && power_state=Suspended in XenAPI convention;
    // we store is_a_template=true for snapshot records — it blocks export.
    void isXvaExportable_snapshot_returnsFalse()
    {
        QVariantMap d = normalVm("Suspended");
        d["is_a_snapshot"] = true;
        d["is_a_template"] = false;
        // allowed_operations for a snapshot won't include "export", but we also
        // check is_a_snapshot via IsSnapshot(). Either path blocks export.
        d["allowed_operations"] = QVariantList{"export"};
        auto vm = makeVm("ref-6", d);
        // Snapshots are filtered by IsSnapshot() → IsXvaExportable() returns false.
        QVERIFY(!vm->IsXvaExportable());
    }

    // ── IsOvfExportable ───────────────────────────────────────────────────────

    void isOvfExportable_haltedWithExportOp_returnsTrue()
    {
        auto vm = makeVm("ref-10", normalVm("Halted"));
        QVERIFY(vm->IsOvfExportable());
    }

    void isOvfExportable_suspendedWithExportOp_returnsTrue()
    {
        auto vm = makeVm("ref-11", normalVm("Suspended"));
        QVERIFY(vm->IsOvfExportable());
    }

    void isOvfExportable_running_returnsFalse()
    {
        // Running VMs cannot be captured into OVF (C# IsVmExportable filter).
        auto vm = makeVm("ref-12", normalVm("Running"));
        QVERIFY(!vm->IsOvfExportable());
    }

    void isOvfExportable_paused_returnsFalse()
    {
        auto vm = makeVm("ref-13", normalVm("Paused"));
        QVERIFY(!vm->IsOvfExportable());
    }

    void isOvfExportable_noExportOp_returnsFalse()
    {
        auto vm = makeVm("ref-14", normalVm("Halted", QVariantList{}));
        QVERIFY(!vm->IsOvfExportable());
    }

    void isOvfExportable_template_returnsFalse()
    {
        QVariantMap d = normalVm("Halted");
        d["is_a_template"] = true;
        auto vm = makeVm("ref-15", d);
        QVERIFY(!vm->IsOvfExportable());
    }

    void isOvfExportable_controlDomain_returnsFalse()
    {
        QVariantMap d = normalVm("Halted");
        d["is_control_domain"] = true;
        auto vm = makeVm("ref-16", d);
        QVERIFY(!vm->IsOvfExportable());
    }

    // ── IsRealVM ─────────────────────────────────────────────────────────────

    void isRealVM_normalVm_returnsTrue()
    {
        auto vm = makeVm("ref-20", normalVm());
        QVERIFY(vm->IsRealVM());
    }

    void isRealVM_template_returnsFalse()
    {
        QVariantMap d = normalVm();
        d["is_a_template"] = true;
        auto vm = makeVm("ref-21", d);
        QVERIFY(!vm->IsRealVM());
    }

    void isRealVM_controlDomain_returnsFalse()
    {
        QVariantMap d = normalVm();
        d["is_control_domain"] = true;
        auto vm = makeVm("ref-22", d);
        QVERIFY(!vm->IsRealVM());
    }

    void ovfStartOrderAndCdDrives()
    {
        OvfEnvelopeData package; // As this program writes them
        for (int i = 0; i < 2; ++i)
        {
            OvfVirtualSystemEntry system;
            system.id = QString("vm-%1").arg(i);
            system.name = system.id;
            system.startOrder = i;
            system.startDelay = 30 * i;
            system.shutdownDelay = 60 * i;
            OvfDiskEntry drive;
            drive.isCdrom = true;
            if (i == 1)
                system.disks << drive;
            package.systems << system;
        }
        const OvfPackage own = OvfPackage::FromXml(OvfWriter().generateXml(package));
        QVERIFY(own.IsValid());
        QCOMPARE(own.StartupBySystem().keys(), QStringList({"vm-0", "vm-1"}));
        const OvfStartup second = own.StartupBySystem().value("vm-1");
        QCOMPARE(QList<int>({second.order, second.startDelay, second.stopDelay}), QList<int>({1, 30, 60}));
        QVERIFY(!own.VirtualHardwareBySystem().value("vm-0").hasCdDrive);
        QVERIFY(own.VirtualHardwareBySystem().value("vm-1").hasCdDrive);

        // As XenCenter and others do
        const OvfPackage other = OvfPackage::FromXml(
            "<?xml version=\"1.0\"?><Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\" xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\" "
            "xmlns:rasd=\"http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_ResourceAllocationSettingData\">"
            "<StartupSection><Info>x</Info><Item ovf:id=\"a\" ovf:order=\"2\" ovf:startDelay=\"5\" ovf:stopDelay=\"7\"/></StartupSection>"
            "<VirtualSystem ovf:id=\"a\"><Info>x</Info><VirtualHardwareSection><Info>x</Info><Item><rasd:InstanceID>1</rasd:InstanceID>"
            "<rasd:ResourceType>16</rasd:ResourceType></Item></VirtualHardwareSection></VirtualSystem></Envelope>");
        QVERIFY(other.IsValid());
        const OvfStartup only = other.StartupBySystem().value("a");
        QCOMPARE(QList<int>({only.order, only.startDelay, only.stopDelay}), QList<int>({2, 5, 7}));
        QVERIFY(other.VirtualHardwareBySystem().value("a").hasCdDrive);
    }

    // ── OvfPackage::XenConfigBySystem — Qt OvfWriter format ──────────────────
    // Format: <xen:Data><xen:Name>key</xen:Name><xen:Value>val</xen:Value></xen:Data>
    // Namespace: http://www.citrix.com/xencenter/2009/xen

    void ovfXenConfig_qtFormat_parsesHvmBootPolicy()
    {
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_qtFormat_parsesHvmBootPolicy);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("myvm"));
        QCOMPARE(cfg["myvm"]["HVM_boot_policy"], QString("BIOS order"));
        QCOMPARE(cfg["myvm"]["platform"], QString("nx=true;acpi=1"));
    }

    void ovfXenConfig_qtFormat_pvBootloader()
    {
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_qtFormat_pvBootloader);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("pvvm"));
        QCOMPARE(cfg["pvvm"]["PV_bootloader"], QString("pygrub"));
        QCOMPARE(cfg["pvvm"]["PV_args"], QString("quiet splash"));
        QVERIFY(!cfg["pvvm"].contains("HVM_boot_policy"));
    }

    // ── OvfPackage::XenConfigBySystem — C# XenAdmin format ───────────────────
    // Format: <citrix:VirtualSystemOtherConfigurationData Name="key"><Value>v</Value>...
    // Namespace: http://schemas.citrix.com/ovf/envelope/1

    void ovfXenConfig_csFormat_parsesBootPolicy()
    {
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_csFormat_parsesBootPolicy);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("csvm"));
        QCOMPARE(cfg["csvm"]["HVM_boot_policy"], QString("BIOS order"));
        QCOMPARE(cfg["csvm"]["HVM_boot_params"], QString("order=dc"));
    }

    void ovfXenConfig_csFormat_recommendationsKeyExcluded()
    {
        // The "recommendations" entry must be skipped by parseXenConfig (handled by parseRecommendations).
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_csFormat_recommendationsKeyExcluded);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("vm1"));
        QVERIFY(!cfg["vm1"].contains("recommendations"));
        QCOMPARE(cfg["vm1"]["HVM_boot_policy"], QString("BIOS order"));
    }

    // ── OvfPackage::XenConfigBySystem — no xen config section ────────────────

    void ovfXenConfig_noXenSection_returnsEmptyMap()
    {
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_noXenSection_returnsEmptyMap);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        // System is present (from VirtualSystem element) but config map is empty
        QVERIFY(cfg.contains("plainvm"));
        QVERIFY(cfg["plainvm"].isEmpty());
    }

    // ── OvfPackage::XenConfigBySystem — multi-VM package ─────────────────────

    void ovfXenConfig_multipleVms_configsAreSeparate()
    {
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_multipleVms_configsAreSeparate);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("vm-hvm"));
        QVERIFY(cfg.contains("vm-pv"));
        QCOMPARE(cfg["vm-hvm"]["HVM_boot_policy"], QString("BIOS order"));
        QVERIFY(!cfg["vm-hvm"].contains("PV_bootloader"));
        QCOMPARE(cfg["vm-pv"]["PV_bootloader"], QString("pygrub"));
        QVERIFY(!cfg["vm-pv"].contains("HVM_boot_policy"));
    }

    void ovfXenConfig_emptyValueAllowed()
    {
        // A key with an empty value should still be stored (it may override a default).
        const QString xml = QString::fromUtf8(kOvfXml_ovfXenConfig_emptyValueAllowed);

        OvfPackage pkg = OvfPackage::FromXml(xml);
        QVERIFY(pkg.IsValid());
        const auto cfg = pkg.XenConfigBySystem();
        QVERIFY(cfg.contains("uefivm"));
        QVERIFY(cfg["uefivm"].contains("HVM_boot_policy"));
        QCOMPARE(cfg["uefivm"]["HVM_boot_policy"], QString(""));
    }

    void loadReportOfAServerIsParsed()
    {
        const QByteArray xml = "<xport><meta><legend><entry>AVERAGE:host:h1:cpu0</entry><entry>AVERAGE:vm:v1:memory</entry>"
                               "<entry>AVERAGE:host:h1:gpu_temperature_0000/00/02.0</entry></legend></meta>"
                               "<data><row><t>1</t><v>0.5</v><v>1024</v><v>NaN</v></row></data></xport>";
        QHash<QString, QMap<QString, double>> values;
        values["host:h2"]["cpu0"] = 1; // from another server
        QVERIFY(MetricUpdater::ParseRrd(xml, values));
        QCOMPARE(values.size(), 3);
        QCOMPARE(values["host:h1"]["cpu0"], 0.5);
        QCOMPARE(values["vm:v1"]["memory"], 1024.0);
        QVERIFY(std::isnan(values["host:h1"]["gpu_temperature_0000/00/02.0"]));
        QVERIFY(!MetricUpdater::ParseRrd("<xport><meta>", values));
    }

    void loadOfAllServersIsFetched()
    {
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        connection.SetHostname("127.0.0.1");
        LoadReportServer server(&connection);
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"uuid", "p"}, {"master", "OpaqueRef:h1"}});
        const auto host = [cache](const QString& name, const QString& address, bool live)
        {
            cache->Update(XenObjectType::HostMetrics, "OpaqueRef:m" + name, QVariantMap{{"live", live}});
            cache->Update(XenObjectType::Host, "OpaqueRef:" + name, QVariantMap{{"uuid", name}, {"address", address}, {"metrics", "OpaqueRef:m" + name}});
        };
        host("h1", "10.0.0.1", true); // Not reachable by that address from here
        host("h2", "localhost", true);
        host("h3", "down.invalid", false);
        server.reports["127.0.0.1"] = {{"host:h1:cpu0", 0.1}, {"vm:a:cpu0", 0.2}};
        server.reports["localhost"] = {{"host:h2:cpu0", 0.3}, {"vm:b:cpu0", 0.4}, {"vm:c:cpu0", 0.5}};

        MetricUpdater* updater = connection.GetMetricUpdater();
        server.update(updater, 2);
        QCOMPARE(server.asked, (QStringList{"127.0.0.1", "localhost"}));
        QCOMPARE(updater->getValue("host", "h1", "cpu0"), 0.1);
        QCOMPARE(updater->getValue("vm", "a", "cpu0"), 0.2);
        QCOMPARE(updater->getValue("host", "h2", "cpu0"), 0.3);
        QCOMPARE(updater->getValue("vm", "b", "cpu0"), 0.4);

        // One VM moves to the other server, one is shut down
        server.reports["127.0.0.1"] = {{"host:h1:cpu0", 0.1}, {"vm:a:cpu0", 0.2}, {"vm:b:cpu0", 0.6}};
        server.reports["localhost"] = {{"host:h2:cpu0", 0.7}};
        server.update(updater, 2);
        QCOMPARE(updater->getValue("vm", "b", "cpu0"), 0.6);
        QVERIFY(!updater->hasMetrics("vm", "c"));
        QCOMPARE(updater->getValue("host", "h2", "cpu0"), 0.7);

        host("h2", "localhost", false);
        server.update(updater, 1);
        QCOMPARE(server.asked, QStringList{"127.0.0.1"});
        QVERIFY(!updater->hasMetrics("host", "h2"));
        QCOMPARE(updater->getValue("vm", "b", "cpu0"), 0.6);
        updater->stop();
        QVERIFY(!updater->hasMetrics("vm", "a"));
    }

    void usedMemoryOfVms_data()
    {
        QTest::addColumn<double>("total");
        QTest::addColumn<double>("free"); // KiB
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("rank");
        QTest::addColumn<double>("used");
        const double gib = 1024.0 * 1024 * 1024;
        QTest::newRow("three quarters free") << 4 * gib << 3.0 * 1024 * 1024 << "1.0 GB of 4.0 GB" << 25 << gib;
        QTest::newRow("without tools") << 2 * gib << 0.0 << "2.0 GB of 2.0 GB" << 100 << 2 * gib;
        QTest::newRow("no value") << 2 * gib << qQNaN() << "-" << 0 << 0.0;
        QTest::newRow("more free than there is") << gib << 2.0 * 1024 * 1024 << "-" << 0 << 0.0;
        QTest::newRow("not reported") << 0.0 << 0.0 << "-" << 0 << 0.0;
    }

    void usedMemoryOfVms()
    {
        QFETCH(double, total);
        QFETCH(double, free);
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.SetHostname("127.0.0.1");
        LoadReportServer server(&connection);
        server.reports["127.0.0.1"] = {{"vm:v:memory", total}, {"vm:v:memory_internal_free", free}};
        server.update(connection.GetMetricUpdater(), 1);

        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:v", QVariantMap{{"uuid", "v"}, {"name_label", "v"}, {"power_state", "Running"}});
        const QSharedPointer<VM> vm = connection.GetCache()->ResolveObject<VM>("OpaqueRef:v");
        QTEST(XenSearch::PropertyAccessorHelper::vmMemoryUsageString(vm.data()), "text");
        QTEST(XenSearch::PropertyAccessorHelper::vmMemoryUsageRank(vm.data()), "rank");
        QTEST(XenSearch::PropertyAccessorHelper::vmMemoryUsageValue(vm.data()), "used");
    }

    void resourceReportListsThePool()
    {
        XenConnection connection;
        connection.SetHostname("pool.example");
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"name_label", "Lab"}, {"uuid", "pool-uuid"}, {"master", "h1"}});
        cache->Update(XenObjectType::Host, "h2", {{"name_label", "host 10"}, {"uuid", "u2"}, {"address", "10.0.0.2"}});
        cache->Update(XenObjectType::Host, "h1", {{"name_label", "host 9"}, {"uuid", "u1"}, {"address", "10.0.0.1"}, {"PIFs", QVariantList{"pif"}},
                                                  {"PBDs", QVariantList{"pbd", "gone"}}, {"cpu_info", QVariantMap{{"cpu_count", "2"}}}});
        cache->Update(XenObjectType::PIF, "pif", {{"device", "eth0"}, {"physical", true}, {"VLAN", -1}, {"MAC", "aa:bb"}, {"host", "h1"}, {"network", "net"}});
        cache->Update(XenObjectType::Network, "net", {{"name_label", "LAN"}, {"MTU", 1500}, {"PIFs", QVariantList{"pif"}}});
        cache->Update(XenObjectType::Network, "himn", {{"name_label", "internal"}, {"other_config", QVariantMap{{"is_guest_installer_network", "true"}}}});
        cache->Update(XenObjectType::PBD, "pbd", {{"host", "h1"}, {"SR", "sr"}, {"device_config", QVariantMap{{"device", "/dev/sda3"}}}});
        cache->Update(XenObjectType::SR, "sr", {{"name_label", "Local"}, {"uuid", "sr-uuid"}, {"type", "lvm"}, {"shared", false}, {"PBDs", QVariantList{"pbd"}},
                                                {"physical_size", 10737418240LL}, {"physical_utilisation", 5368709120LL}, {"virtual_allocation", 1073741824LL}});
        cache->Update(XenObjectType::VDI, "vdi", {{"name_label", "root"}, {"SR", "sr"}, {"type", "user"}, {"virtual_size", 1073741824LL}});
        cache->Update(XenObjectType::VDI, "orphan", {{"name_label", "orphan"}, {"SR", "gone"}, {"type", "user"}, {"virtual_size", 1024}});
        cache->Update(XenObjectType::VBD, "vbd", {{"VM", "vm"}, {"VDI", "vdi"}, {"type", "Disk"}, {"bootable", true}});
        cache->Update(XenObjectType::VBD, "lost", {{"VM", "vm"}, {"VDI", "gone"}, {"type", "Disk"}, {"bootable", true}});
        cache->Update(XenObjectType::VIF, "vif", {{"VM", "vm"}, {"device", "1"}, {"MAC", "cc:dd"}});
        cache->Update(XenObjectType::VMGuestMetrics, "guest", {{"networks", QVariantMap{{"1/ip", "10.0.0.7"}, {"1/ipv4/0", "10.0.0.7"}, {"1/ipv6/0", "fe80::1"},
                                                                                       {"11/ip", "10.0.0.9"}, {"1/name", "x"}}}});
        cache->Update(XenObjectType::VMMetrics, "metrics", {{"VCPUs_number", 2}});
        cache->Update(XenObjectType::VM, "vm", {{"name_label", "web, \"main\""}, {"name_description", "two\nlines"}, {"uuid", "vm-uuid"}, {"power_state", "Running"},
                                                {"resident_on", "h1"}, {"VBDs", QVariantList{"vbd", "lost"}}, {"VIFs", QVariantList{"vif"}},
                                                {"guest_metrics", "guest"}, {"metrics", "metrics"}});
        cache->Update(XenObjectType::VM, "template", {{"name_label", "template"}, {"is_a_template", true}});
        cache->Update(XenObjectType::PGPU, "gpu", {{"uuid", "gpu-uuid"}, {"host", "h1"}, {"PCI", "pci"}});
        cache->Update(XenObjectType::PGPU, "gpu2", {{"uuid", "gpu2-uuid"}, {"host", "h1"}, {"PCI", "gone"}});
        cache->Update(XenObjectType::PCI, "pci", {{"pci_id", "0000:02:00.0"}, {"device_name", "Card"}});

        const QHash<QString, double> metrics{
            {"host:u1:cpu0", 0.5}, {"host:u1:cpu1", 0.1}, {"host:u1:memory_total_kib", 4194304}, {"host:u1:memory_free_kib", 1048576},
            {"host:u1:pif_eth0_rx", 2048}, {"host:u1:pif_eth0_tx", 1024}, {"host:u1:gpu_temperature_0000/02/00.0", 61},
            {"vm:vm-uuid:cpu0", 1}, {"vm:vm-uuid:cpu1", 0}, {"vm:vm-uuid:memory", 1073741824}, {"vm:vm-uuid:memory_internal_free", 262144}};
        auto source = [&metrics](const QString& type, const QString& uuid, const QString& metric)
        {
            return metrics.value(type + ":" + uuid + ":" + metric, std::nan(""));
        };
        ResourceReport report(&connection, source, false);
        QList<int> progress;
        QVERIFY(report.Collect([&progress](int percent) { progress.append(percent); return true; }));
        QCOMPARE(progress.first(), 0);
        QCOMPARE(progress.last(), 100);

        auto rows = [&report](int table) { return report.Tables().at(table).Rows; };
        auto cell = [&report](int table, int row, const QString& header)
        {
            return report.Tables().at(table).Rows.at(row).at(report.Tables().at(table).Headers.indexOf(header));
        };
        QCOMPARE(report.Tables().size(), 6);
        for (const ResourceReport::Table& table : report.Tables())
        {
            for (const QStringList& row : table.Rows)
                QCOMPARE(row.size(), table.Headers.size());
        }

        QCOMPARE(rows(0).size(), 2);
        QCOMPARE(cell(0, 0, "Name"), QString("host 9")); // natural order
        QCOMPARE(cell(0, 0, "Pool coordinator"), QString("Yes"));
        QCOMPARE(cell(0, 0, "CPU Usage"), QString("30% of 2 CPUs"));
        QCOMPARE(cell(0, 0, "Used Memory"), QString("75% of 4.00 GB"));
        QCOMPARE(cell(0, 0, "Network (avg / max KBs)"), QString("3/3"));
        QCOMPARE(cell(0, 0, "Disk"), QString("50% (5.00 GB) used of 10.00 GB total (1.00 GB allocated)"));
        QCOMPARE(cell(0, 1, "Pool coordinator"), QString("No"));
        for (const char* header : {"CPU Usage", "Used Memory", "Network (avg / max KBs)", "Disk", "Uptime"})
            QCOMPARE(cell(0, 1, header), QString("-"));

        QCOMPARE(rows(1).size(), 1); // without the hidden one
        QCOMPARE(cell(1, 0, "Type"), QString("Built-in network"));
        QCOMPARE(cell(1, 0, "VLAN"), QString("-"));
        QCOMPARE(cell(1, 0, "Location"), QString("host 9:u1"));
        QCOMPARE(cell(2, 0, "Location"), QString("device:/dev/sda3"));
        QCOMPARE(cell(3, 0, "Location"), QString("-"));
        QCOMPARE(cell(3, 1, "Location"), QString("Local"));

        QCOMPARE(rows(4).size(), 1); // without the template
        QCOMPARE(cell(4, 0, "Address"), QString("10.0.0.7, fe80::1"));
        QCOMPARE(cell(4, 0, "MAC"), QString("cc:dd"));
        QCOMPARE(cell(4, 0, "Running on"), QString("host 9"));
        QCOMPARE(cell(4, 0, "Used Memory"), QString("75% of 1.00 GB"));
        QCOMPARE(cell(4, 0, "CPU Usage"), QString("50% of 2 CPUs"));
        QCOMPARE(cell(4, 0, "Disk"), QString("root:1.00 GB"));

        QCOMPARE(rows(5).size(), 2);
        const int card = cell(5, 0, "UUID") == "gpu-uuid" ? 0 : 1;
        QCOMPARE(cell(5, card, "Name"), QString("Card"));
        QCOMPARE(cell(5, 1 - card, "Name"), QString("gpu2-uuid"));
        QCOMPARE(cell(5, card, "PCI Bus Path"), QString("0000:02:00.0"));
        QCOMPARE(cell(5, card, "Temperature (\u00b0C)"), QString("61"));
        QCOMPARE(cell(5, card, "Used Memory"), QString("-"));
        QCOMPARE(cell(5, 1 - card, "PCI Bus Path"), QString("-"));

        const QString csv = QString::fromUtf8(report.ToCsv());
        QVERIFY(csv.startsWith("Pool:Lab\nUUID:pool-uuid\n\nServers\nName,UUID,"));
        QVERIFY(csv.contains("\n\"web, \"\"main\"\"\",Running,vm-uuid,"));
        QVERIFY(csv.contains(",\"two\nlines\"\n"));

        ResourceReport all(&connection, source, true);
        QVERIFY(all.Collect());
        QCOMPARE(all.Tables().at(1).Rows.size(), 2);
        ResourceReport stopped(&connection, source, true);
        QVERIFY(!stopped.Collect([](int percent) { return percent == 0; }));
    }

    void transfersFollowTheServerToTheRightHost()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QTemporaryDir dir;
        const QString path = dir.filePath("disk.vhd");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(QByteArray(1024 * 1024, 'x')) > 0);
        file.close();

        using Mode = UploadTestServer::Mode;
        UploadTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                QVector<Mode>{Mode::Redirect, Mode::Accept, Mode::Redirect, Mode::Accept} + QVector<Mode>(6, Mode::Redirect));
        server.setDownload("the disk");
        const int port = server.startListening();
        QVERIFY(port > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(port)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        HttpClient client;
        QVERIFY2(client.putFile(path, "127.0.0.1", "/import_raw_vdi", {{"session_id", "OpaqueRef:s"}, {"vdi", "v"}}), qPrintable(client.lastError()));
        QTRY_COMPARE_WITH_TIMEOUT(server.received().size(), 1, 5000);
        QCOMPARE(server.received().at(0).size(), 1024 * 1024);
        QVERIFY2(client.getFile("127.0.0.1", "/export_raw_vdi", {{"session_id", "OpaqueRef:s"}, {"vdi", "v"}}, path), qPrintable(client.lastError()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("the disk"));
        const QString put = "PUT /import_raw_vdi?session_id=OpaqueRef:s&vdi=v HTTP/1.1", get = "GET /export_raw_vdi?session_id=OpaqueRef:s&vdi=v HTTP/1.1";
        QCOMPARE(server.requests(), QStringList({"127.0.0.1:443 " + put, "127.0.0.2:443 " + put, "127.0.0.1:443 " + get, "127.0.0.2:443 " + get}));

        // Not for ever
        QVERIFY(!client.getFile("127.0.0.1", "/export_raw_vdi", {}, path));
        QVERIFY2(client.lastError().contains("redirected"), qPrintable(client.lastError()));
        QCOMPARE(server.requests().size(), 10);
    }

    void uploadReadsTheAnswerBeforeTheFileIsSent()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QTemporaryFile file;
        QVERIFY(file.open());
        const QByteArray data = QByteArray("0123456789abcdef").repeated(1536 * 1024); // more than the buffers hold
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();

        using Mode = UploadTestServer::Mode;
        UploadTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {Mode::Accept, Mode::Refuse, Mode::Silent, Mode::BreakOff, Mode::Stall});
        const int port = server.startListening();
        QVERIFY(port > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(port)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        HttpClient client;
        QVERIFY2(client.putFile(file.fileName(), "127.0.0.1", "/host_restore", {{"task_id", "t"}}), qPrintable(client.lastError()));
        QTRY_COMPARE_WITH_TIMEOUT(server.received().size(), 1, 5000);
        QVERIFY(server.received().at(0) == data);

        QVERIFY(!client.putFile(file.fileName(), "127.0.0.1", "/host_restore", {}));
        QVERIFY2(client.lastError().startsWith("HTTP error 403"), qPrintable(client.lastError()));
        QTRY_COMPARE_WITH_TIMEOUT(server.received().size(), 2, 5000);
        QCOMPARE(server.received().at(1).size(), 0); // nothing is sent after a refusal

        // A server that doesn't answer can be given up
        QElapsedTimer timer;
        timer.start();
        QVERIFY(!client.putFile(file.fileName(), "127.0.0.1", "/host_restore", {}, nullptr, [&timer]() { return timer.elapsed() > 1500; }));
        QCOMPARE(client.lastError(), QString("Operation cancelled by user"));
        QVERIFY(timer.elapsed() < 10000);

        QVERIFY(!client.putFile(file.fileName(), "127.0.0.1", "/host_restore", {}));
        QVERIFY(!client.lastError().isEmpty());

        // Data that the server doesn't take is not counted as sent
        int progress = 0;
        timer.restart();
        QVERIFY(!client.putFile(file.fileName(), "127.0.0.1", "/host_restore", {}, [&progress](int percent) { progress = percent; },
                                [&timer]() { return timer.elapsed() > 2500; }));
        QCOMPARE(client.lastError(), QString("Operation cancelled by user"));
        QVERIFY2(progress < 100, qPrintable(QString::number(progress)));
    }

    void vhdCompleteness()
    {
        QTemporaryDir dir;
        const QString name = dir.filePath("disk.vhd");
        const auto complete = [&name](const QByteArray& data)
        {
            QFile file(name);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush() && VhdFile::IsComplete(name);
        };
        const QByteArray vhd = makeVhd(2);
        QVERIFY(complete(vhd));
        QVERIFY(complete(makeVhd(0)));
        QVERIFY(!complete(QByteArray()));
        QVERIFY(!complete(vhd.left(512))); // ends with the first copy of the footer
        QVERIFY(!complete(vhd.left(2048)));
        QVERIFY(!complete(vhd.left(vhd.size() - 512)));
        QVERIFY(!complete(vhd.left(vhd.size() - 1)));
        QVERIFY(!complete(QByteArray(vhd).remove(2560, 512))); // a piece is missing in the middle
        QByteArray fixedFooter = vhd.right(512);
        fixedFooter[63] = 2;
        QVERIFY(complete(QByteArray(6 * 1024 * 1024, 0) + fixedFooter));
        QVERIFY(!complete(QByteArray(5 * 1024 * 1024, 0) + fixedFooter));
        QVERIFY(!VhdFile::IsComplete(dir.filePath("missing.vhd")));
        QVERIFY(!complete(QByteArray(4096, 'x')));
        QCOMPARE(VhdFile::VirtualSize(dir.filePath("disk.vhd")), qint64(0));
        QVERIFY(complete(vhd));
        QCOMPARE(VhdFile::VirtualSize(dir.filePath("disk.vhd")), qint64(6 * 1024 * 1024));
    }

    void decompressedFileIsCompleteOrGone()
    {
        QTemporaryDir dir;
        QByteArray content;
        for (int i = 0; content.size() < 3 * 1024 * 1024; ++i)
            content += QByteArray::number(i) + '\n';
        QFile file(dir.filePath("disk.vhd"));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(content) == content.size());
        file.close();
        OvfEnvelopeData package;
        OvfVirtualSystemEntry system;
        OvfDiskEntry disk;
        disk.href = "disk.vhd";
        system.disks << disk;
        package.systems << system;
        QVERIFY(OvfWriter().compressVhds(package, dir.path()));
        QVERIFY(!file.exists());

        const QString compressed = dir.filePath("disk.vhd.gz");
        std::atomic<int> steps{0};
        const auto run = [&]()
        {
            DecompressGzAction action(compressed, file.fileName());
            steps = 0;
            connect(&action, &AsyncOperation::progressChanged, &action, [&steps]() { ++steps; }, Qt::DirectConnection);
            action.RunAsync();
            QTest::qWaitFor([&action]() { return action.GetState() > AsyncOperation::Running; }, 10000);
            QThreadPool::globalInstance()->waitForDone(5000);
            return action.GetState() == AsyncOperation::Completed ? QString("completed") : "failed: " + action.GetErrorMessage();
        };
        QCOMPARE(run(), QString("completed"));
        QVERIFY(steps > 2); // The user sees it move
        QVERIFY(file.open(QIODevice::ReadOnly) && file.readAll() == content);
        file.close();

#ifdef Q_OS_UNIX
        {
            // Writing beyond this size fails, like on a full disk
            rlimit unlimited{};
            QCOMPARE(getrlimit(RLIMIT_FSIZE, &unlimited), 0);
            const auto oldHandler = std::signal(SIGXFSZ, SIG_IGN);
            const auto restore = qScopeGuard([&]()
            {
                setrlimit(RLIMIT_FSIZE, &unlimited);
                std::signal(SIGXFSZ, oldHandler);
            });
            rlimit limited = unlimited;
            limited.rlim_cur = 1024 * 1024;
            QCOMPARE(setrlimit(RLIMIT_FSIZE, &limited), 0);
            const QString result = run();
            QVERIFY2(result.startsWith("failed: ") && result.contains(file.fileName()), qPrintable(result));
            QVERIFY(!file.exists());
        }
#endif

        QVERIFY(QFile::resize(compressed, QFileInfo(compressed).size() - 100)); // Like after a broken download
        const QString result = run();
        QVERIFY2(result.startsWith("failed: "), qPrintable(result));
        QVERIFY(!file.exists());
    }

    void exportedVmsKeepTheirDisks_data()
    {
        QTest::addColumn<bool>("compress");
        QTest::newRow("plain") << false;
        QTest::newRow("compressed") << true;
    }

    void exportedVmsKeepTheirDisks()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, compress);
        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "task.create")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ""}, {"error_info", QJsonArray()}};
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        QList<QSharedPointer<VM>> vms;
        for (const QString& name : {QString("web"), QString("db")}) // Each has a disk of its own, and both use another one
        {
            cache->Update(XenObjectType::VM, name, QVariantMap{{"name_label", name}, {"uuid", name + "-uuid"}, {"VBDs", QStringList{name + "0", name + "1"}}});
            cache->Update(XenObjectType::VBD, name + "0", QVariantMap{{"VM", name}, {"VDI", name + "-disk"}, {"type", "Disk"}, {"userdevice", "0"}});
            cache->Update(XenObjectType::VBD, name + "1", QVariantMap{{"VM", name}, {"VDI", "shared"}, {"type", "Disk"}, {"userdevice", "1"}});
            cache->Update(XenObjectType::VDI, name + "-disk", QVariantMap{{"name_label", "Root"}, {"uuid", name + "-vdi"}, {"virtual_size", 4 * 1024 * 1024}});
            vms.append(cache->ResolveObject<VM>(name));
        }
        cache->Update(XenObjectType::VDI, "shared", QVariantMap{{"name_label", "Shared"}, {"uuid", "shared-vdi"}, {"virtual_size", 4 * 1024 * 1024}});

        UploadTestServer server(cert, key, {});
        server.setDownload(makeVhd(1));
        const int downloadPort = server.startListening();
        QVERIFY(downloadPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(downloadPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        QTemporaryDir dir;
        ExportApplianceAction action(vms, dir.path(), "web.backup", {}, false, true, QString(), QString(), true, compress, true);
        action.RunSync(&session);
        QVERIFY2(action.GetState() == AsyncOperation::Completed, qPrintable(action.GetErrorMessage()));
        QCOMPARE(server.requests().size(), 3);

        const QString suffix = compress ? ".vhd.gz" : ".vhd";
        for (const QString& file : {QString("web.backup/web.backup.ovf"), QString("web.backup.ova")})
        {
            const OvfPackage package(dir.filePath(file));
            QVERIFY2(package.IsValid(), qPrintable(package.ParseError()));
            QCOMPARE(package.PackageName(), QString("web.backup"));
            QCOMPARE(package.DiskFileRefs(), QStringList({"web-vdi" + suffix, "shared-vdi" + suffix, "db-vdi" + suffix}));
            QCOMPARE(package.DiskFileRefsBySystem().value("web-uuid"), QStringList({"web-vdi" + suffix, "shared-vdi" + suffix}));
            QCOMPARE(package.DiskFileRefsBySystem().value("db-uuid"), QStringList({"db-vdi" + suffix, "shared-vdi" + suffix}));
        }
        QTemporaryDir extracted;
        QString error;
        QVERIFY2(OvfPackage::ExtractAllToDir(dir.filePath("web.backup.ova"), extracted.path(), error), qPrintable(error));
        QVERIFY2(OvfPackage::VerifyManifest(extracted.path(), "web.backup", error), qPrintable(error));
        QCOMPARE(QDir(extracted.path()).entryList(QDir::Files).size(), 5); // Three disks, the descriptor and the manifest
    }

    void ovaMayHaveBigFiles()
    {
        const qint64 big = 9LL * 1024 * 1024 * 1024; // More than fits in the usual size field
        const QByteArray header = TarHeader::Create("disk.vhd", big);
        QCOMPARE(header.size(), 512);
        QCOMPARE(header.mid(124, 12), QByteArray::fromHex("800000000000000240000000")); // As GNU tar writes it
        QCOMPARE(TarHeader::Create("disk.vhd", (1LL << 33) - 1).mid(124, 12), QByteArray("77777777777\0", 12));

        // Reads the headers of an archive: names and sizes
        const auto read = [](QByteArray archive)
        {
            QBuffer buffer(&archive);
            buffer.open(QIODevice::ReadOnly);
            QStringList entries;
            TarHeader entry;
            TarHeader::Result result;
            while ((result = entry.Read(buffer)) == TarHeader::Entry)
                entries.append(QString("%1 %2").arg(entry.Name).arg(entry.Size));
            if (result == TarHeader::Damaged)
                entries.append("damaged");
            return entries.join(", ");
        };
        const QString longName = QString("n").repeated(150) + ".vhd";
        QCOMPARE(read(header), QString("disk.vhd %1").arg(big));
        QCOMPARE(read(TarHeader::Create(longName, big) + QByteArray(1024, '\0')), QString("%1 %2").arg(longName).arg(big));

        // A size that is only in the pax header, like Python and others write it
        QByteArray pax = TarHeader::Create("pax", 0), entry = TarHeader::Create("disk.vhd", 0);
        const QByteArray records = "19 size=9663676416\n16 path=big.vhd\n";
        QByteArray extension = TarHeader::Create("pax", records.size());
        extension[156] = 'x';
        quint32 sum = 0;
        for (int i = 0; i < 512; ++i)
            sum += i >= 148 && i < 156 ? uchar(' ') : uchar(extension.at(i));
        extension.replace(148, 6, QByteArray::number(sum, 8).rightJustified(6, '0'));
        QCOMPARE(read(extension + records + QByteArray(512 - records.size(), '\0') + entry), QString("big.vhd %1").arg(big));

        // Something that isn't a header must not be taken for one
        QCOMPARE(read(QByteArray(512, 'x')), QString("damaged"));
        QCOMPARE(read(QByteArray(header).replace(124, 3, "zzz")), QString("damaged"));

#ifdef Q_OS_UNIX // The file has a hole there
        QTemporaryDir dir;
        const QByteArray ovf = "<Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\"><VirtualSystem id=\"web\"/></Envelope>";
        QFile ova(dir.filePath("big.ova"));
        QVERIFY(ova.open(QIODevice::WriteOnly));
        ova.write(header);
        QVERIFY(ova.seek(512 + big));
        ova.write(TarHeader::Create("vm.ovf", ovf.size()) + ovf + QByteArray(TarHeader::PaddingAfter(ovf.size()) + 1024, '\0'));
        ova.close();
        const OvfPackage package(ova.fileName());
        QVERIFY2(package.IsValid(), qPrintable(package.ParseError()));
        QCOMPARE(package.VirtualSystemNames(), QStringList({"web"}));
#endif
    }

    void vmsHaveTheirOwnNetworkAdapters()
    {
        const auto adapter = [](const QString& connection, const QString& name, const QString& address)
        {
            return QString("<Item><rasd:Address>%1</rasd:Address><rasd:Connection>%2</rasd:Connection>"
                           "<rasd:ElementName>%3</rasd:ElementName><rasd:ResourceType>10</rasd:ResourceType></Item>").arg(address, connection, name);
        };
        const QString uuid = "0c3f1a52-6d0f-4b7e-9d2b-3a4c5d6e7f80";
        const QString begin = "<VirtualSystem ovf:id=\"%1\"><VirtualHardwareSection>", end = "</VirtualHardwareSection></VirtualSystem>";
        const OvfPackage package = OvfPackage::FromXml(
            "<Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\" xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\" "
            "xmlns:rasd=\"http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_ResourceAllocationSettingData\">"
            "<NetworkSection><Network ovf:name=\"LAN\"/><Network ovf:name=\"" + uuid + "\"/></NetworkSection><VirtualSystemCollection ovf:id=\"all\">"
            + begin.arg("a") + adapter("LAN", "Network adapter 1", "02:11:22:33:44:5F") + adapter("LAN", "Network adapter 2", "0211223344aa") + end // Like VMware
            + begin.arg("b") + adapter(uuid, "DMZ", "02-11-22-33-44-55") + adapter("", "Other", "generated") + end // Like XenCenter
            + begin.arg("c") + end
            + "</VirtualSystemCollection></Envelope>");
        QVERIFY2(package.IsValid(), qPrintable(package.ParseError()));
        const auto adapters = [&package](const QString& id)
        {
            QStringList list;
            for (const OvfNetworkAdapter& item : package.VirtualHardwareBySystem().value(id).networkAdapters)
                list << item.name + "|" + item.connection + "|" + item.mac;
            return list;
        };
        QCOMPARE(adapters("a"), QStringList({"LAN|LAN|02:11:22:33:44:5F", "LAN|LAN|02:11:22:33:44:aa"}));
        QCOMPARE(adapters("b"), QStringList({"DMZ|" + uuid + "|02:11:22:33:44:55", "Other||"}));
        QCOMPARE(adapters("c"), QStringList());
    }

    void vmsInAPackageCanHaveTheSameName()
    {
        const auto system = [](const QString& id, const QString& name, int memory, const QString& disk)
        {
            return QString("<VirtualSystem%1>%2<VirtualHardwareSection>"
                           "<Item><rasd:ResourceType>4</rasd:ResourceType><rasd:VirtualQuantity>%3</rasd:VirtualQuantity></Item>"
                           "<Item><rasd:HostResource>ovf:/disk/%4</rasd:HostResource><rasd:ResourceType>17</rasd:ResourceType></Item>"
                           "<xen:Data><xen:Name>PV_args</xen:Name><xen:Value>%4</xen:Value></xen:Data>"
                           "</VirtualHardwareSection></VirtualSystem>")
                .arg(id.isEmpty() ? id : QString(" ovf:id=\"%1\"").arg(id), name.isEmpty() ? name : QString("<Name>%1</Name>").arg(name))
                .arg(memory).arg(disk);
        };
        const OvfPackage package = OvfPackage::FromXml(
            "<Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\" xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\" "
            "xmlns:xen=\"http://www.citrix.com/xencenter/2009/xen\" "
            "xmlns:rasd=\"http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_ResourceAllocationSettingData\">"
            "<References><File ovf:id=\"fa\" ovf:href=\"a.vhd\"/><File ovf:id=\"fb\" ovf:href=\"b.vhd\"/></References>"
            "<DiskSection><Disk ovf:diskId=\"a\" ovf:fileRef=\"fa\"/><Disk ovf:diskId=\"b\" ovf:fileRef=\"fb\"/></DiskSection>"
            "<VirtualSystemCollection ovf:id=\"all\">"
            + system("1", "web", 1024, "a") + system("2", "web", 2048, "b") // Fine
            + system("2", "db", 3072, "a") + system("", "", 4096, "b") // Wrong, but still not to be mixed up
            + "</VirtualSystemCollection></Envelope>");
        QVERIFY2(package.IsValid(), qPrintable(package.ParseError()));
        QCOMPARE(package.VirtualSystemIds(), QStringList({"1", "2", "2 (2)", "VM 4"}));
        QCOMPARE(package.VirtualSystemNames(), QStringList({"web", "web", "db", "VM 4"}));
        for (int i = 0; i < 4; ++i)
        {
            const QString id = package.VirtualSystemIds().at(i), disk = i % 2 ? "b" : "a";
            QCOMPARE(package.VirtualHardwareBySystem().value(id).memoryBytes, qint64(i + 1) * 1024 * 1024 * 1024);
            QCOMPARE(package.DiskFileRefsBySystem().value(id), QStringList({disk + ".vhd"}));
            QCOMPARE(package.XenConfigBySystem().value(id).value("PV_args"), disk);
        }
    }

    void importedFilesAreRecognized_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<int>("format");

        const QByteArray tar = TarHeader::Create("ova.xml", 0) + QByteArray(1024, '\0');
        QByteArray oldTar = tar; // Without the "ustar" mark, like the archives of XenServer
        oldTar.replace(257, 8, QByteArray(8, '\0'));
        quint32 sum = 0;
        for (int i = 0; i < 512; ++i)
            sum += i >= 148 && i < 156 ? uchar(' ') : uchar(oldTar.at(i));
        oldTar.replace(148, 6, QByteArray::number(sum, 8).rightJustified(6, '0'));

        const QByteArray vhd = makeVhd(1);
        // A fixed VHD is the disk itself and a footer. This one starts like the boot code of Windows.
        QByteArray boot = QByteArray::fromHex("33c08ed0bc007c8ec08ed8be007cbf00");
        const QByteArray fixed = boot + QByteArray(4096 - boot.size(), '\0') + vhd.right(512);
        const QByteArray vmdk = QByteArray("KDMV\1\0\0\0", 8) + QByteArray(1024, '\0');
        const QByteArray ovf = "<?xml version=\"1.0\"?><Envelope/>";
        const QByteArray gz = QByteArray::fromHex("1f8b0800000000000003");

        QTest::newRow("dynamic vhd") << "disk.vhd" << vhd << int(ImportFile::Vhd);
        QTest::newRow("fixed vhd") << "disk.vhd" << fixed << int(ImportFile::Vhd);
        QTest::newRow("vhd by content") << "disk.img" << fixed << int(ImportFile::Vhd);
        QTest::newRow("vhd by name") << "DISK.VHD" << boot + QByteArray(1024, '\0') << int(ImportFile::Vhd);
        QTest::newRow("vmdk") << "disk.vmdk" << vmdk << int(ImportFile::Vmdk);
        QTest::newRow("renamed vmdk") << "disk.vhd" << vmdk << int(ImportFile::Vmdk);
        QTest::newRow("xva") << "vm.xva" << tar << int(ImportFile::Xva);
        QTest::newRow("old xva") << "vm.xva" << oldTar << int(ImportFile::Xva);
        QTest::newRow("xva by content") << "vm.backup" << oldTar << int(ImportFile::Xva);
        QTest::newRow("compressed xva") << "vm.xva.gz" << gz << int(ImportFile::CompressedXva);
        QTest::newRow("ova") << "vm.ova" << tar << int(ImportFile::Ova);
        QTest::newRow("compressed ova") << "vm.ova" << gz << int(ImportFile::CompressedOva);
        QTest::newRow("ovf") << "vm.ovf" << ovf << int(ImportFile::Ovf);
        QTest::newRow("ovf by content") << "vm.xml" << ovf << int(ImportFile::Ovf);
        QTest::newRow("something else") << "disk.img" << boot + QByteArray(1024, '\0') << int(ImportFile::Unknown);
        QTest::newRow("empty") << "empty" << QByteArray() << int(ImportFile::Unknown);
    }

    void importedFilesAreRecognized()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, content);
        QFETCH(int, format);
        QTemporaryDir dir;
        QFile file(dir.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), qint64(content.size()));
        file.close();
        QCOMPARE(int(ImportFile::Detect(file.fileName())), format);
    }

    void ovfSizesHaveUnits_data()
    {
        QTest::addColumn<QString>("unit");
        QTest::addColumn<double>("memoryBytes"); // of 4096
        QTest::addColumn<double>("diskBytes"); // of 4096
        const double kb = 4096.0 * 1024, mb = kb * 1024, gb = mb * 1024;
        QTest::newRow("none") << QString() << mb << 4096.0;
        QTest::newRow("unknown") << QString("pages") << mb << 4096.0;
        QTest::newRow("bytes") << QString("bytes") << 4096.0 << 4096.0;
        QTest::newRow("byte") << QString("byte") << 4096.0 << 4096.0;
        QTest::newRow("2^10") << QString("byte * 2^10") << kb << kb;
        QTest::newRow("2^20") << QString("byte * 2^20") << mb << mb; // XenCenter and VMware
        QTest::newRow("no spaces") << QString("byte*2^30") << gb << gb;
        QTest::newRow("product") << QString("byte * 1024 * 1024") << mb << mb;
        QTest::newRow("names") << QString("MegaBytes") << mb << mb;
        QTest::newRow("symbols") << QString("GB") << gb << gb;
        QTest::newRow("absurd") << QString("byte * 2^2000") << mb << 4096.0;
    }

    void ovfSizesHaveUnits()
    {
        QFETCH(QString, unit);
        QFETCH(double, memoryBytes);
        QFETCH(double, diskBytes);
        const QString xml = QString("<Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\" xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\" "
            "xmlns:rasd=\"http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_ResourceAllocationSettingData\">"
            "<References><File ovf:id=\"f\" ovf:href=\"disk.vhd\"/></References>"
            "<DiskSection><Disk ovf:diskId=\"d\" ovf:fileRef=\"f\" ovf:capacity=\"4096\"%1/></DiskSection>"
            "<VirtualSystem ovf:id=\"web\"><VirtualHardwareSection>"
            "<Item>%2<rasd:ResourceType>4</rasd:ResourceType><rasd:VirtualQuantity>4096</rasd:VirtualQuantity></Item>"
            "<Item><rasd:HostResource>ovf:/disk/d</rasd:HostResource><rasd:ResourceType>17</rasd:ResourceType></Item>"
            "</VirtualHardwareSection></VirtualSystem></Envelope>")
            .arg(unit.isEmpty() ? QString() : QString(" ovf:capacityAllocationUnits=\"%1\"").arg(unit),
                 unit.isEmpty() ? QString() : QString("<rasd:AllocationUnits>%1</rasd:AllocationUnits>").arg(unit));
        const OvfPackage package = OvfPackage::FromXml(xml);
        QVERIFY2(package.IsValid(), qPrintable(package.ParseError()));
        const OvfVirtualHardware hardware = package.VirtualHardwareBySystem().value("web");
        QCOMPARE(double(hardware.memoryBytes), memoryBytes);
        QCOMPARE(double(hardware.diskSizesByHref.value("d")), diskBytes);
    }

    void applianceExportNeedsTheWholeDisk_data()
    {
        QTest::addColumn<bool>("whole");
        QTest::addColumn<QString>("status");
        QTest::addColumn<QString>("error");
        QTest::newRow("complete") << true << "success" << QString();
        QTest::newRow("server-failed") << false << "failure" << QString("VDI_IO_ERROR");
        QTest::newRow("server-failed-at-the-end") << true << "failure" << QString("VDI_IO_ERROR");
        QTest::newRow("server-gone") << false << "gone" << QString("whole disk");
    }

    void applianceExportNeedsTheWholeDisk()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, whole);
        QFETCH(QString, status);
        QFETCH(QString, error);
        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([status](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "task.create")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record" && status == "gone")
                answer = QJsonObject{{"api_error", QJsonArray{"HANDLE_INVALID", "task", "OpaqueRef:task"}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", status}, {"progress", 1.0}, {"result", ""}, {"error_info", QJsonArray{"VDI_IO_ERROR", "Device I/O errors"}}};
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "web"}, {"uuid", "vm-uuid"}, {"VBDs", QStringList{"OpaqueRef:vbd"}}});
        cache->Update(XenObjectType::VBD, "OpaqueRef:vbd", QVariantMap{{"VM", "OpaqueRef:vm"}, {"VDI", "OpaqueRef:vdi"}, {"type", "Disk"}, {"userdevice", "0"}});
        cache->Update(XenObjectType::VDI, "OpaqueRef:vdi", QVariantMap{{"name_label", "Data"}, {"uuid", "vdi-uuid"}, {"virtual_size", 6 * 1024 * 1024}});

        const QByteArray vhd = makeVhd(2);
        UploadTestServer server(cert, key, {});
        server.setDownload(whole ? vhd : vhd.left(vhd.size() / 2));
        const int downloadPort = server.startListening();
        QVERIFY(downloadPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(downloadPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        // An earlier export with the same name
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("backup"));
        const QString diskPath = dir.filePath("backup/vdi-uuid.vhd");
        QFile earlier(diskPath);
        QVERIFY(earlier.open(QIODevice::WriteOnly) && earlier.write("earlier") == 7);
        earlier.close();

        ExportApplianceAction action({cache->ResolveObject<VM>("OpaqueRef:vm")}, dir.path(), "backup", {}, false, false,
                                     QString(), QString(), false, false, false);
        action.RunSync(&session);
        QCOMPARE(action.GetState(), error.isEmpty() ? AsyncOperation::Completed : AsyncOperation::Failed);
        QCOMPARE(action.HasError(), !error.isEmpty());
        QVERIFY2(action.GetErrorMessage().contains(error), qPrintable(action.GetErrorMessage()));
        QVERIFY(earlier.open(QIODevice::ReadOnly));
        QVERIFY(earlier.readAll() == (error.isEmpty() ? vhd : QByteArray("earlier")));
        QCOMPARE(QFile::exists(dir.filePath("backup/backup.ovf")), error.isEmpty());
        QCOMPARE(QDir(dir.filePath("backup")).entryList({"*.part", "*.tmp"}).size(), 0);
        QStringList methods;
        for (const QJsonObject& request : api.recordedRequests())
            methods.append(request.value("method").toString());
        QVERIFY(methods.contains("task.destroy"));
    }

    void uploadedDiskIsKeptIfTheTaskHasIt_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<QString>("result");
        QTest::addColumn<bool>("kept");
        QTest::addColumn<QString>("status");
        const QString disk = "<value>OpaqueRef:disk</value>";
        QTest::newRow("sent") << int(UploadTestServer::Accept) << disk << true << "success";
        QTest::newRow("broken-off-but-complete") << int(UploadTestServer::BreakOff) << disk << true << "success";
        QTest::newRow("broken-off") << int(UploadTestServer::BreakOff) << QString() << false << "success";
        QTest::newRow("task-failed") << int(UploadTestServer::Accept) << QString() << false << "failure";
        QTest::newRow("task-cancelled") << int(UploadTestServer::Accept) << QString() << false << "cancelled";
        QTest::newRow("refused") << int(UploadTestServer::Refuse) << QString() << false << "pending"; // The server won't end the task
    }

    void uploadedDiskIsKeptIfTheTaskHasIt()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, mode);
        QFETCH(QString, result);
        QFETCH(bool, kept);
        QFETCH(QString, status);
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write(QByteArray(24 * 1024 * 1024, 'x'));
        file.close();

        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([result, status](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "VDI.create")
                answer = "OpaqueRef:disk";
            else if (method == "task.create")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", status}, {"progress", 1.0}, {"result", result}, {"error_info", QJsonArray()}};
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        UploadTestServer server(cert, key, {UploadTestServer::Mode(mode)});
        const int uploadPort = server.startListening();
        QVERIFY(uploadPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(uploadPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        UploadTestAction action(&connection, file.fileName());
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QCOMPARE(action.GetState(), kept ? AsyncOperation::Completed : status == "cancelled" ? AsyncOperation::Cancelled : AsyncOperation::Failed);
        QCOMPARE(action.Disk, kept ? QString("OpaqueRef:disk") : QString());
        int destroyed = 0;
        for (const QJsonObject& request : api.recordedRequests())
            destroyed += request.value("method").toString() == "VDI.destroy";
        QCOMPARE(destroyed, kept ? 0 : 1);
    }

    void refusedVmTransferEnds_data()
    {
        QTest::addColumn<bool>("import");
        QTest::addColumn<QString>("status");
        QTest::addColumn<QString>("error");
        for (const bool import : {true, false})
        {
            const QByteArray name = import ? "import" : "export";
            QTest::newRow(name + " not started") << import << "pending" << "HTTP error 403";
            QTest::newRow(name + " with a reason") << import << "failure" << "TEST_REASON";
        }
    }

    void refusedVmTransferEnds()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, import);
        QFETCH(QString, status);
        QFETCH(QString, error);
        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        const auto destroyed = std::make_shared<std::atomic<bool>>(false);
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([status, destroyed](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "task.create")
                answer = "OpaqueRef:task";
            else if (method == "task.destroy")
            {
                *destroyed = true;
                answer = "";
            } else if (method == "task.get_record" && *destroyed)
                answer = QJsonObject{{"api_error", QJsonArray{"HANDLE_INVALID", "task", "OpaqueRef:task"}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", status}, {"progress", 0.0}, {"result", ""}, {"error_info", QJsonArray{"TEST_REASON"}}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"uuid", "vm-uuid"}};
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "web"}, {"uuid", "vm-uuid"}});

        UploadTestServer server(cert, key, {UploadTestServer::Forbid});
        const int transferPort = server.startListening();
        QVERIFY(transferPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(transferPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        QTemporaryDir dir;
        QFile file(dir.filePath("in.xva"));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("xva") == 3);
        file.close();
        std::unique_ptr<AsyncOperation> action;
        if (import)
            action.reset(new ImportVmAction(&connection, QString(), file.fileName(), "OpaqueRef:sr"));
        else
            action.reset(new ExportVmAction(connection.GetCache()->ResolveObject<VM>("OpaqueRef:vm"), QSharedPointer<Host>(), dir.filePath("out.xva")));
        action->RunAsync();
        const bool ended = QTest::qWaitFor([&action]() { return action->GetState() > AsyncOperation::Running; }, 8000);
        if (!ended)
            action->Cancel();
        QThreadPool::globalInstance()->waitForDone(5000);
        QVERIFY(ended);
        QCOMPARE(action->GetState(), AsyncOperation::Failed);
        QVERIFY2(action->GetErrorMessage().contains(error), qPrintable(action->GetErrorMessage()));
        QVERIFY(*destroyed);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList({"in.xva"}));
    }

    void snapshotDisksAreDeleted_data()
    {
        QTest::addColumn<QString>("refused");
        QTest::addColumn<bool>("fails");
        QTest::newRow("all deleted") << "" << false;
        QTest::newRow("one refused") << "TEST_REASON" << true;
        QTest::newRow("one already gone") << "HANDLE_INVALID" << false;
    }

    void snapshotDisksAreDeleted()
    {
        QFETCH(QString, refused);
        QFETCH(bool, fails);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([refused](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            if (method == "VM.get_record")
                answer = QJsonObject{{"power_state", "Halted"}, {"suspend_VDI", "OpaqueRef:NULL"}, {"VBDs", QJsonArray{"first", "second", "foreign"}}};
            else if (method == "VBD.get_record")
                answer = QJsonObject{{"VDI", "disk of " + ref}, {"other_config", ref == "foreign" ? QJsonObject() : QJsonObject{{"owner", ""}}}};
            else if (method == "VDI.destroy" && ref == "disk of first" && !refused.isEmpty())
                answer = QJsonObject{{"api_error", QJsonArray{refused, "VDI", ref}}};
            else if (method.endsWith(".destroy"))
                answer = "";
            else
                return false;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VM, "snapshot", QVariantMap{{"name_label", "snapshot"}, {"is_a_snapshot", true}, {"power_state", "Halted"},
                                                                 {"VBDs", QStringList{"first", "second", "foreign"}}});
        for (const QString& name : {"first", "second", "foreign"})
            cache->Update(XenObjectType::VBD, name, QVariantMap{{"VM", "snapshot"}, {"VDI", "disk of " + name},
                                                                {"other_config", name == "foreign" ? QVariantMap() : QVariantMap{{"owner", ""}}}});

        VMSnapshotDeleteAction action(cache->ResolveObject<VM>("snapshot"));
        action.RunSync(&session);
        QStringList deleted;
        for (const QJsonObject& request : server.recordedRequests())
        {
            if (request.value("method").toString().endsWith(".destroy"))
                deleted << request.value("params").toArray().at(1).toString();
        }
        QCOMPARE(deleted, QStringList({"snapshot", "disk of first", "disk of second"}));
        QCOMPARE(action.HasError(), fails);
        QCOMPARE(action.GetErrorMessage().contains(refused) && !refused.isEmpty(), fails);
    }

    void firstSharedStorageBecomesDefault_data()
    {
        QTest::addColumn<bool>("attach");
        QTest::addColumn<bool>("another");
        QTest::newRow("created") << false << false;
        QTest::newRow("attached") << true << false;
        QTest::newRow("another one created") << false << true;
        QTest::newRow("another one attached") << true << true;
    }

    void firstSharedStorageBecomesDefault()
    {
        QFETCH(bool, attach);
        QFETCH(bool, another);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            if (method == "session.login_with_password")
                return false;
            if (method == "SR.create")
                answer = "OpaqueRef:sr";
            else if (method == "SR.get_PBDs")
                answer = QJsonArray();
            else if (method == "host.get_all")
                answer = QJsonArray{"OpaqueRef:h"};
            else if (method == "pool.get_all")
                answer = QJsonArray{"OpaqueRef:p"};
            else if (method.startsWith("Async."))
                answer = "task of " + method;
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0},
                                     {"result", ref.endsWith("SR.introduce") ? "<value>OpaqueRef:sr</value>"
                                                : ref.endsWith("PBD.create") ? "<value>OpaqueRef:pbd</value>" : ""}};
            else
                answer = "";
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:p", QVariantMap{{"uuid", "p"}, {"master", "OpaqueRef:h"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"uuid", "h"}, {"name_label", "h"}});
        // The event of the new SR can arrive before the action ends
        for (const QString& ref : another ? QStringList{"OpaqueRef:sr", "OpaqueRef:other"} : QStringList{"OpaqueRef:sr"})
            cache->Update(XenObjectType::SR, ref, QVariantMap{{"uuid", ref}, {"content_type", "user"}, {"shared", true}});

        std::unique_ptr<AsyncOperation> action;
        if (attach)
            action.reset(new SrIntroduceAction(&connection, "uuid", "nfs", "", "nfs", "user", QVariantMap(), nullptr));
        else
            action.reset(new SrCreateAction(&connection, cache->ResolveObject<Host>("OpaqueRef:h"), "nfs", "", "nfs", "user", true,
                                            QVariantMap(), QVariantMap(), nullptr));
        action->RunSync(&session);
        QVERIFY2(!action->HasError(), qPrintable(action->GetErrorMessage()));
        QCOMPARE(action->GetResult(), QString("OpaqueRef:sr"));

        QStringList set;
        for (const QJsonObject& request : server.recordedRequests())
        {
            const QJsonArray params = request.value("params").toArray();
            if (request.value("method").toString().startsWith("pool.set_"))
                set << request.value("method").toString() + " " + params.at(1).toString() + " " + params.at(2).toString();
        }
        set.sort();
        QCOMPARE(set, another ? QStringList() : QStringList({"pool.set_crash_dump_SR OpaqueRef:p OpaqueRef:sr",
                                                             "pool.set_default_SR OpaqueRef:p OpaqueRef:sr",
                                                             "pool.set_suspend_image_SR OpaqueRef:p OpaqueRef:sr"}));
    }

    void cancelStopsBeforeTheNextStep_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("tooLate"); // The server ends the task normally nevertheless
        QTest::addColumn<QString>("only"); // What the server is asked to do
        for (const bool tooLate : {false, true})
        {
            const char* suffix = tooLate ? ", too late for the first step" : "";
            QTest::addRow("detach%s", suffix) << "detach" << tooLate << "Async.PBD.unplug pbd2";
            QTest::addRow("repair%s", suffix) << "repair" << tooLate << "Async.PBD.plug pbd1";
            QTest::addRow("repair, new connection%s", suffix) << "repair new" << tooLate << "Async.PBD.create ";
            QTest::addRow("attach%s", suffix) << "attach" << tooLate << "Async.SR.forget sr";
            QTest::addRow("bond%s", suffix) << "bond" << tooLate << "Async.Bond.destroy bond1";
        }
    }

    void cancelStopsBeforeTheNextStep()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, what);
        QFETCH(bool, tooLate);
        QFETCH(QString, only);

        QMutex mutex;
        QStringList calls;
        QSemaphore reached, mayGoOn;
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            const QString ref = params.at(1).toString();
            answer = "";
            if (method == "host.get_all")
                answer = QJsonArray{"host1", "host2"};
            else if (method == "SR.get_PBDs")
                answer = what == "repair new" ? QJsonArray{"pbd0"} : QJsonArray{"pbd1", "pbd2"};
            else if (method == "PBD.get_record")
                answer = QJsonObject{{"host", "host" + ref.right(1)}, {"currently_attached", false}, {"device_config", QJsonObject{{"a", "b"}}}};
            else if (method == "SR.get_by_uuid")
                answer = "sr";
            else if (method.startsWith("Async.") || method == "network.destroy")
            {
                bool isFirst = false;
                {
                    const QMutexLocker locker(&mutex);
                    isFirst = calls.isEmpty();
                    calls << method + " " + ref;
                }
                answer = isFirst ? "first" : "later";
                if (isFirst)
                {
                    reached.release();
                    mayGoOn.tryAcquire(1, 10000);
                }
            } else if (method == "task.get_record")
                answer = QJsonObject{{"status", ref == "first" && !tooLate ? "cancelled" : "success"}, {"progress", 1.0}, {"result", "new"}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"master", "host1"}});
        cache->Update(XenObjectType::SR, "sr", {{"uuid", "sr"}, {"name_label", "nfs"}, {"shared", true}, {"PBDs", QVariantList{"pbd1", "pbd2"}}});
        for (const QString& n : {QString("1"), QString("2")})
        {
            cache->Update(XenObjectType::Host, "host" + n, {{"uuid", "host" + n}, {"name_label", "host" + n}});
            cache->Update(XenObjectType::PBD, "pbd" + n, {{"uuid", "pbd" + n}, {"host", "host" + n}, {"SR", "sr"}, {"currently_attached", true}});
            cache->Update(XenObjectType::PIF, "nic" + n, {{"uuid", "nic" + n}, {"device", "eth0"}, {"host", "host" + n}, {"physical", true}, {"VLAN", -1}});
            cache->Update(XenObjectType::PIF, "pif" + n, {{"uuid", "pif" + n}, {"device", "bond0"}, {"host", "host" + n}, {"network", "net"}, {"VLAN", -1}});
            cache->Update(XenObjectType::Bond, "bond" + n, {{"uuid", "bond" + n}, {"master", "pif" + n}, {"slaves", QVariantList{"nic" + n}}, {"primary_slave", "nic" + n}});
        }
        cache->Update(XenObjectType::Network, "net", {{"uuid", "net"}, {"PIFs", QVariantList{"pif1", "pif2"}}});

        std::unique_ptr<AsyncOperation> action;
        if (what == "detach")
            action.reset(new DetachSrAction(&connection, "sr", "nfs", true, nullptr));
        else if (what.startsWith("repair"))
            action.reset(new SrRepairAction(cache->ResolveObject<SR>("sr")));
        else if (what == "attach")
            action.reset(new SrIntroduceAction(&connection, "uuid", "nfs", "", "nfs", "user", QVariantMap(), nullptr));
        else
            action.reset(new DestroyBondAction(&connection, "bond1"));
        action->RunAsync();
        const bool wasReached = QTest::qWaitFor([&reached]() { return reached.tryAcquire(); }, 10000);
        action->Cancel();
        mayGoOn.release();
        QTRY_VERIFY_WITH_TIMEOUT(action->GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QVERIFY(wasReached);
        const QMutexLocker locker(&mutex);
        if (what == "bond" && calls.value(0).endsWith("bond2"))
            only.replace("bond1", "bond2"); // The order of the servers doesn't matter here
        QCOMPARE(calls, QStringList{only});
        QCOMPARE(int(action->GetState()), int(AsyncOperation::Cancelled));
        QVERIFY(!action->GetDescription().contains("Successfully"));
    }

    void sriovIsEnabledOnAllServersOrFails_data()
    {
        QTest::addColumn<int>("failsAt"); // Which server; 0 is none
        QTest::addColumn<int>("cancelAt");
        QTest::addColumn<bool>("tooLate"); // The server ends the task normally nevertheless
        QTest::addColumn<QString>("expected");
        QTest::addColumn<int>("state");
        const int failed = int(AsyncOperation::Failed), cancelled = int(AsyncOperation::Cancelled);
        QTest::newRow("fine") << 0 << 0 << false << "network.create, pif1, pif2, pif3" << int(AsyncOperation::Completed);
        QTest::newRow("coordinator fails") << 1 << 0 << false << "network.create, pif1, network.destroy" << failed;
        QTest::newRow("another server fails") << 2 << 0 << false << "network.create, pif1, pif2" << failed;
        QTest::newRow("last server fails") << 3 << 0 << false << "network.create, pif1, pif2, pif3" << failed;
        QTest::newRow("cancelled at the first") << 0 << 1 << false << "network.create, pif1, network.destroy" << cancelled;
        QTest::newRow("cancelled at the second") << 0 << 2 << false << "network.create, pif1, pif2" << cancelled;
        QTest::newRow("cancelled too late") << 0 << 2 << true << "network.create, pif1, pif2" << cancelled;
    }

    void sriovIsEnabledOnAllServersOrFails()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(int, failsAt);
        QFETCH(int, cancelAt);
        QFETCH(bool, tooLate);
        QFETCH(QString, expected);
        QFETCH(int, state);

        QMutex mutex;
        QStringList calls;
        QSemaphore reached, mayGoOn;
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            const QString ref = params.at(1).toString();
            const int number = ref.right(1).toInt();
            answer = "";
            if (method == "task.get_record")
            {
                const bool isCancelled = number == cancelAt && !tooLate;
                answer = QJsonObject{{"status", isCancelled ? "cancelled" : number == failsAt ? "failure" : "success"},
                                     {"progress", 1.0}, {"result", ""}, {"error_info", QJsonArray{"NETWORK_SRIOV_ENABLE_FAILED", ref, "x"}}};
            } else if (method.startsWith("network.") || method == "Async.network_sriov.create")
            {
                const bool isCreation = method == "Async.network_sriov.create";
                {
                    const QMutexLocker locker(&mutex);
                    calls << (isCreation ? ref : method);
                }
                answer = isCreation ? "task" + ref.right(1) : "net";
                if (isCreation && number == cancelAt)
                {
                    reached.release();
                    mayGoOn.tryAcquire(1, 10000);
                }
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"master", "host1"}});
        for (const QString& n : {QString("1"), QString("2"), QString("3")})
        {
            cache->Update(XenObjectType::Host, "host" + n, {{"uuid", "host" + n}, {"name_label", "host" + n}});
            cache->Update(XenObjectType::PIF, "pif" + n, {{"uuid", "pif" + n}, {"device", "eth0"}, {"host", "host" + n}, {"VLAN", -1}});
        }

        CreateSriovAction action(&connection, "fast", "", {"pif2", "pif1", "pif3"}, false);
        action.RunAsync();
        bool wasReached = true;
        if (cancelAt > 0)
        {
            wasReached = QTest::qWaitFor([&reached]() { return reached.tryAcquire(); }, 10000);
            action.Cancel();
            mayGoOn.release();
        }
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QVERIFY(wasReached);
        const QMutexLocker locker(&mutex);
        QCOMPARE(calls.join(", "), expected);
        QCOMPARE(int(action.GetState()), state);
    }

    void certificateInstallationWithoutAnswer_data()
    {
        QTest::addColumn<QString>("install"); // The answers: fine, lost, or an error
        QTest::addColumn<QString>("firstQuery"); // What the first question about the certificate gets
        QTest::addColumn<bool>("succeeds");
        QTest::addColumn<bool>("certificateError");
        QTest::newRow("answered") << "" << "new" << true << false;
        QTest::newRow("answer lost") << "lost" << "new" << true << false;
        QTest::newRow("lost afterwards") << "" << "lost" << true << false;
        QTest::newRow("still the old one") << "lost" << "old" << true << false;
        QTest::newRow("refused") << "SERVER_CERTIFICATE_INVALID" << "new" << false << true;
        QTest::newRow("query fails") << "" << "SESSION_INVALID" << false << false;
    }

    void certificateInstallationWithoutAnswer()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, install);
        QFETCH(QString, firstQuery);
        QFETCH(bool, succeeds);
        QFETCH(bool, certificateError);

        std::atomic<int> installations{0}, queries{0};
        const QString certFile = QFINDTESTDATA("transport-testdata/server-cert.pem"), keyFile = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer server(certFile, keyFile, {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            const auto special = [&answer](const QString& what)
            {
                if (what == "lost")
                    answer = QJsonObject{{"cut_off", true}};
                else
                    answer = QJsonObject{{"api_error", QJsonArray{what, "x"}}};
            };
            answer = "";
            if (method == "host.install_server_certificate")
            {
                ++installations;
                if (!install.isEmpty())
                    special(install);
            } else if (method == "host.get_record")
            {
                const bool isFirst = queries++ == 0;
                if (isFirst && firstQuery != "new" && firstQuery != "old")
                    special(firstQuery);
                else
                    answer = QJsonObject{{"certificates", QJsonArray{isFirst ? firstQuery : QString("new")}}};
            } else if (method == "Certificate.get_record")
                answer = QJsonObject{{"uuid", params.at(1)}};
            else if (method.toLower() == "certificate.get_record")
                answer = QJsonObject{{"api_error", QJsonArray{"MESSAGE_METHOD_UNKNOWN", method}}}; // The server is particular about it
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"master", "host1"}});
        cache->Update(XenObjectType::HostMetrics, "metrics", {{"uuid", "metrics"}, {"live", true}});
        cache->Update(XenObjectType::Certificate, "old", {{"uuid", "old"}, {"host", "host1"}});
        cache->Update(XenObjectType::Host, "host1", {{"uuid", "host1"}, {"name_label", "host1"}, {"metrics", "metrics"}, {"certificates", QVariantList{"old"}}});

        InstallServerCertificateAction action(cache->ResolveObject<Host>("host1"), keyFile, certFile, {});
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 20000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QCOMPARE(int(action.GetState()), int(succeeds ? AsyncOperation::Completed : AsyncOperation::Failed));
        QCOMPARE(!action.CertificateError().isEmpty(), certificateError);
        QCOMPARE(installations.load(), 1); // Never sent again
        QVERIFY(connection.IsConnected() && !connection.GetExpectDisruption());
    }

    void repairResyncsTheCluster_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<bool>("fails");
        QTest::addColumn<QString>("expected");
        QTest::newRow("gfs2") << "gfs2" << false << "Cluster.pool_resync cluster, Async.PBD.plug pbd1";
        QTest::newRow("gfs2, no success") << "gfs2" << true << "Cluster.pool_resync cluster, Async.PBD.plug pbd1";
        QTest::newRow("nfs") << "nfs" << false << "Async.PBD.plug pbd1";
    }

    void repairResyncsTheCluster()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, type);
        QFETCH(bool, fails);
        QFETCH(QString, expected);

        QMutex mutex;
        QStringList calls;
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            if (method == "session.login_with_password")
                return false;
            answer = "";
            if (method == "host.get_all")
                answer = QJsonArray{"host1"};
            else if (method == "SR.get_PBDs")
                answer = QJsonArray{"pbd1"};
            else if (method == "PBD.get_record")
                answer = QJsonObject{{"host", "host1"}, {"currently_attached", false}, {"device_config", QJsonObject{{"a", "b"}}}};
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ""}};
            else if (method.startsWith("Async.") || method.startsWith("Cluster."))
            {
                const QMutexLocker locker(&mutex);
                calls << method + " " + params.at(1).toString();
                if (method.startsWith("Async."))
                    answer = "task";
                else if (fails)
                    answer = QJsonObject{{"api_error", QJsonArray{"INTERNAL_ERROR", "x"}}};
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"master", "host1"}});
        cache->Update(XenObjectType::Host, "host1", {{"uuid", "host1"}, {"name_label", "host1"}});
        cache->Update(XenObjectType::Cluster, "cluster", {{"uuid", "cluster"}});
        cache->Update(XenObjectType::SR, "sr", {{"uuid", "sr"}, {"name_label", "sr"}, {"type", type}, {"shared", true}, {"PBDs", QVariantList{"pbd1"}}});

        SrRepairAction action(cache->ResolveObject<SR>("sr"));
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        const QMutexLocker locker(&mutex);
        QCOMPARE(calls.join(", "), expected);
        QCOMPARE(int(action.GetState()), int(AsyncOperation::Completed));
    }

    void newStorageMayWaitForServers_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<bool>("kept");
        QTest::newRow("offline") << "HOST_OFFLINE" << true;
        QTest::newRow("booting") << "HOST_STILL_BOOTING" << true;
        QTest::newRow("cannot be reached from the server") << "SR_BACKEND_FAILURE_73" << false;
    }

    void newStorageMayWaitForServers()
    {
        QFETCH(QString, error);
        QFETCH(bool, kept);
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([error](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QString ref = params.size() > 1 ? params.at(1).toString() : QString();
            answer = "";
            if (method == "session.login_with_password")
                return false;
            if (method == "SR.create")
                answer = "OpaqueRef:sr";
            else if (method == "SR.get_PBDs")
                answer = QJsonArray{"down", "up"};
            else if (method == "PBD.get_currently_attached")
                answer = ref == "up";
            else if (method == "PBD.plug")
                answer = QJsonObject{{"api_error", QJsonArray{error, "OpaqueRef:h2"}}};
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::Host, "OpaqueRef:h", QVariantMap{{"uuid", "h"}, {"name_label", "h"}});

        SrCreateAction action(&connection, connection.GetCache()->ResolveObject<Host>("OpaqueRef:h"), "nfs", "", "nfs", "user", true,
                              QVariantMap(), QVariantMap(), nullptr);
        action.RunSync(&session);
        QCOMPARE(action.HasError(), !kept);
        QStringList methods;
        for (const QJsonObject& request : server.recordedRequests())
            methods << request.value("method").toString();
        QCOMPARE(methods.contains("SR.forget"), !kept);
        QCOMPARE(methods.contains("SR.set_other_config"), kept);
    }

    void operatingSystemNames_data()
    {
        QTest::addColumn<QString>("reported");
        QTest::addColumn<QString>("shown");
        QTest::newRow("Linux") << "Debian GNU/Linux 12 (bookworm)" << "Debian GNU/Linux 12 (bookworm)";
        QTest::newRow("Windows") << "Microsoft Windows Server 2019 Standard|C:\\Windows|\\Device\\Harddisk0\\Partition2"
                                 << "Windows Server 2019 Standard";
        QTest::newRow("registered sign") << QString::fromUtf8("Microsoft\u00AE Windows Vista|C:\\Windows") << "Windows Vista";
        QTest::newRow("only the vendor") << "Microsoft" << "Microsoft";
        QTest::newRow("empty") << "" << "Unknown";
        QTest::newRow("no guest metrics") << QString() << "Unknown";
    }

    void operatingSystemNames()
    {
        QFETCH(QString, reported);
        QFETCH(QString, shown);
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        if (!reported.isNull())
            cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:gm", QVariantMap{{"os_version", QVariantMap{{"name", reported}}}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"},
            {"guest_metrics", reported.isNull() ? XENOBJECT_NULL : "OpaqueRef:gm"}});
        QCOMPARE(cache->ResolveObject<VM>("OpaqueRef:vm")->GetOSName(), shown);
    }

    void finishedExportIsKept_data()
    {
        QTest::addColumn<bool>("blocked");
        QTest::newRow("old file replaced") << false;
        QTest::newRow("cannot be renamed") << true;
    }

    void finishedExportIsKept()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, blocked);
        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method == "task.create")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ""}};
            else if (method == "VM.get_record")
                answer = QJsonObject{{"uuid", "vm-uuid"}};
            else if (method == "task.destroy")
                answer = "";
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        connection.GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "web"}, {"uuid", "vm-uuid"}});

        UploadTestServer server(cert, key, {UploadTestServer::Accept});
        server.setDownload("new export");
        const int transferPort = server.startListening();
        QVERIFY(transferPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(transferPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        // Neither a folder with something in it nor its content can be replaced
        QTemporaryDir dir;
        const QString target = dir.filePath("out.xva");
        const QString old = blocked ? target + "/old" : target;
        QVERIFY(!blocked || QDir().mkdir(target));
        const auto content = [](const QString& name)
        {
            QFile file(name);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("not there");
        };
        {
            QFile file(old);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write("old export") == 10);
        }

        ExportVmAction action(connection.GetCache()->ResolveObject<VM>("OpaqueRef:vm"), QSharedPointer<Host>(), target);
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 8000);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QCOMPARE(action.GetState(), blocked ? AsyncOperation::Failed : AsyncOperation::Completed);
        QCOMPARE(content(old), blocked ? QByteArray("old export") : QByteArray("new export"));
        QCOMPARE(content(target + ".tmp"), blocked ? QByteArray("new export") : QByteArray("not there"));
        QCOMPARE(action.GetErrorMessage().contains("out.xva.tmp"), blocked);
    }

    void importReportsWhatWentWrong_data()
    {
        QTest::addColumn<bool>("appliance");
        QTest::addColumn<QString>("refused");
        QTest::addColumn<QString>("compression");
        QTest::newRow("appliance gzip") << true << "" << "gzip";
        QTest::newRow("appliance gzip, not declared") << true << "" << "undeclared";
        QTest::newRow("appliance damaged gzip") << true << "decompress" << "damaged";
        QTest::newRow("appliance other compression") << true << "unknown way" << "bzip2";
        for (const bool appliance : {false, true})
        {
            for (const char* refused : {"", "VBD.create", "VIF.create", "VTPM.create", "Async.VM.start"})
            {
                if (!appliance || qstrcmp(refused, "VTPM.create") != 0)
                    QTest::newRow(qPrintable(QString(appliance ? "appliance " : "image ") + refused)) << appliance << QString(refused) << QString();
            }
        }
    }

    void importReportsWhatWentWrong()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, appliance);
        QFETCH(QString, refused);
        QFETCH(QString, compression);
        QTemporaryDir dir;
        const auto write = [&dir](const QString& name, const QByteArray& data)
        {
            QFile file(dir.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        const QByteArray vhd = makeVhd(1);
        QVERIFY(write("disk.vhd", vhd));
        QString diskName = "disk.vhd";
        if (!compression.isEmpty() && compression != "bzip2")
        {
            OvfEnvelopeData package;
            OvfVirtualSystemEntry system;
            OvfDiskEntry disk;
            disk.href = diskName;
            system.disks << disk;
            package.systems << system;
            QVERIFY(OvfWriter().compressVhds(package, dir.path()));
            diskName = package.systems.first().disks.first().href;
            QCOMPARE(diskName, QString("disk.vhd.gz"));
            QCOMPARE(OvfWriter().generateXml(package).count("ovf:compression=\"gzip\""), 1);
            if (compression == "damaged")
                QVERIFY(QFile::resize(dir.filePath(diskName), QFileInfo(dir.filePath(diskName)).size() / 2));
        }
        const QByteArray attribute = compression.isEmpty() || compression == "undeclared" ? QByteArray()
            : "ovf:compression=\"" + (compression == "damaged" ? QByteArray("gzip") : compression.toLatin1()) + "\"";
        QVERIFY(write("vm.ovf", "<?xml version=\"1.0\"?><Envelope xmlns=\"http://schemas.dmtf.org/ovf/envelope/1\" "
                                "xmlns:ovf=\"http://schemas.dmtf.org/ovf/envelope/1\"><References><File ovf:id=\"f\" ovf:href=\"" + diskName.toLatin1() + "\" " + attribute + "/></References>"
                                "<StartupSection><Info>x</Info><Item ovf:id=\"vm-1\" ovf:order=\"2\" ovf:startDelay=\"5\" ovf:stopDelay=\"7\"/></StartupSection>"
                                "<VirtualSystem ovf:id=\"vm-1\"><Info>x</Info><Name>web</Name><VirtualHardwareSection><Info>x</Info><Item>"
                                "<ResourceType>15</ResourceType></Item></VirtualHardwareSection></VirtualSystem></Envelope>"));

        const QString cert = QFINDTESTDATA("transport-testdata/server-cert.pem");
        const QString key = QFINDTESTDATA("transport-testdata/server-key.pem");
        TransportTestServer api(cert, key, {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([refused](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            const QJsonObject record = params.at(1).toObject();
            QStringList needed;
            if (method == "VM.create") // What has no default in xapi's data model
            {
                needed = QStringList{"name_label", "name_description", "user_version", "is_a_template", "affinity", "memory_static_max", "memory_dynamic_max",
                                     "memory_dynamic_min", "memory_static_min", "VCPUs_params", "VCPUs_max", "VCPUs_at_startup", "actions_after_shutdown",
                                     "actions_after_reboot", "actions_after_crash", "PV_bootloader", "PV_kernel", "PV_ramdisk", "PV_args", "PV_bootloader_args",
                                     "PV_legacy_args", "HVM_boot_policy", "HVM_boot_params", "platform", "PCI_bus", "other_config", "recommendations"};
                if (record.value("HVM_boot_policy").toString().isEmpty() || record.value("affinity") != QJsonValue("OpaqueRef:NULL"))
                    needed.append("a usable value");
            } else if (method == "VBD.create")
                needed = QStringList{"VM", "VDI", "userdevice", "bootable", "mode", "type", "empty", "other_config", "qos_algorithm_type", "qos_algorithm_params"};
            else if (method == "VIF.create")
                needed = QStringList{"VM", "network", "device", "MAC", "MTU", "other_config", "qos_algorithm_type", "qos_algorithm_params"};
            for (const QString& field : needed)
            {
                if (!record.contains(field))
                {
                    answer = QJsonObject{{"api_error", QJsonArray{"FIELD_MISSING", field}}};
                    return true;
                }
            }
            if (method == refused)
                answer = QJsonObject{{"api_error", QJsonArray{"TEST_REFUSED", method}}};
            else if (method == "VM.create")
                answer = "OpaqueRef:vm";
            else if (method == "VDI.create")
                answer = "OpaqueRef:disk";
            else if (method == "VBD.create" || method == "VIF.create" || method == "VTPM.create")
                answer = "OpaqueRef:device";
            else if (method == "VM.get_allowed_VBD_devices")
                answer = QJsonArray{"0", "1"};
            else if (method == "task.create" || method == "Async.VM.start")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", "<value>OpaqueRef:disk</value>"}, {"error_info", QJsonArray()}};
            else
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        UploadTestServer server(cert, key, {UploadTestServer::Accept});
        const int uploadPort = server.startListening();
        QVERIFY(uploadPort > 0);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(uploadPort)));
        const auto noProxy = qScopeGuard([]() { QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); });

        std::unique_ptr<AsyncOperation> action;
        if (appliance)
        {
            OvfVmMapping vm;
            vm.virtualSystemId = "vm-1";
            OvfDiskMapping disk;
            disk.diskHref = diskName;
            disk.targetSrRef = "OpaqueRef:sr";
            vm.diskMappings << disk;
            OvfNetworkMapping network;
            network.targetNetworkRef = "OpaqueRef:network";
            vm.networkMappings << network;
            action.reset(new ImportApplianceAction(&connection, dir.filePath("vm.ovf"), {vm}, false, false, false, QString(), true));
        } else
        {
            action.reset(new ImportImageAction(&connection, "web", 2, 1024, "OpaqueRef:sr", "OpaqueRef:network", QString(), dir.filePath("disk.vhd"),
                                               0, ImportImageAction::BootMode_UefiSecure, true, true, false, QString()));
        }
        QMutex shownMutex;
        QStringList shown;
        connect(action.get(), &AsyncOperation::descriptionChanged, action.get(), [&](const QString& text)
        {
            const QMutexLocker locker(&shownMutex);
            shown << text;
        }, Qt::DirectConnection);
        connect(action.get(), &AsyncOperation::progressChanged, action.get(), [&](int percent)
        {
            const QMutexLocker locker(&shownMutex);
            shown << QString::number(percent);
        }, Qt::DirectConnection);
        action->RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action->GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);

        QStringList destroyed, methods, drives, startup;
        for (const QJsonObject& request : api.recordedRequests())
        {
            const QJsonObject record = request.value("params").toArray().at(1).toObject();
            if (request.value("method").toString() == "VBD.create" && record.value("empty").toBool())
                drives << record.value("type").toString() + record.value("userdevice").toString();
            if (request.value("method").toString() == "VM.create" && appliance)
            {
                for (const char* field : {"order", "start_delay", "shutdown_delay"})
                    startup << QString::number(record.value(field).toInt());
            }
            if (request.value("method").toString() == "VDI.create") // The disk is bigger than the file
                QCOMPARE(request.value("params").toArray().at(1).toObject().value("virtual_size").toDouble(), 4.0 * 1024 * 1024);
            const QString method = request.value("method").toString();
            methods.append(method);
            if (method == "VM.create")
                QCOMPARE(request.value("params").toArray().at(1).toObject().value("name_label").toString(), QString("web"));
            if (method == "VM.destroy" || method == "VDI.destroy")
                destroyed.append(request.value("params").toArray().at(1).toString());
        }
        QVERIFY2(action->GetState() == (refused.isEmpty() ? AsyncOperation::Completed : AsyncOperation::Failed), qPrintable(action->GetErrorMessage()));
        if (refused.isEmpty())
        {
            const QMutexLocker locker(&shownMutex);
            QVERIFY2(shown.contains(appliance ? "Creating VM record for 'web'..." : "Creating VM 'web'...") && shown.contains("15") && shown.contains("100"), qPrintable(shown.join(", ")));
            QVERIFY2(shown.filter("Uploading disk").size() == 1, qPrintable(shown.join(", ")));
            QCOMPARE(action->GetDescription(), QString(appliance ? "Import complete." : "Import of 'web' complete."));
        }
        if (refused.isEmpty() || refused == "Async.VM.start") // An imported VM is kept, even if it doesn't start
            QCOMPARE(destroyed, QStringList());
        else if (refused == "VTPM.create" || !compression.isEmpty())
            QCOMPARE(destroyed, QStringList({"OpaqueRef:vm"}));
        else
            QCOMPARE(destroyed, QStringList({"OpaqueRef:vm", "OpaqueRef:disk"}));
        if (refused.isEmpty())
        {
            QTRY_COMPARE_WITH_TIMEOUT(server.received().size(), 1, 5000);
            QVERIFY(server.received().at(0) == vhd);
        }
        if (!compression.isEmpty() && !refused.isEmpty())
            QVERIFY2(action->GetErrorMessage().contains(refused), qPrintable(action->GetErrorMessage()));
        else if (!refused.isEmpty())
            QVERIFY2(action->GetErrorMessage().contains("TEST_REFUSED"), qPrintable(action->GetErrorMessage()));
        else
        {
            QVERIFY(methods.contains("VBD.create") && methods.contains("VIF.create") && methods.contains("Async.VM.start"));
            QCOMPARE(drives, appliance ? QStringList("CD0") : QStringList());
            QCOMPARE(startup, appliance ? QStringList({"2", "5", "7"}) : QStringList());
        }
    }

    void secondaryInterfacesCanBeRenamedAndChanged_data()
    {
        QTest::addColumn<bool>("isPool");
        QTest::addColumn<QString>("newName"); // Empty: change the address instead, DNS: only the DNS servers
        QTest::newRow("rename, server") << false << "backup";
        QTest::newRow("rename, pool") << true << "backup";
        QTest::newRow("new address, server") << false << "";
        QTest::newRow("new address, pool") << true << "";
        QTest::newRow("only DNS, pool") << true << "DNS";
    }

    void secondaryInterfacesCanBeRenamedAndChanged()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, isPool);
        QFETCH(QString, newName);
        const bool onlyDns = newName == "DNS";

        // Like a real server, this one doesn't add a key that is already there
        QMutex mutex;
        QMap<QString, QString> purposes{{"OpaqueRef:pif1", "storage"}};
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([&mutex, &purposes](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            QMutexLocker locker(&mutex);
            const QString ref = params.at(1).toString();
            answer = "";
            if (method == "PIF.remove_from_other_config")
                purposes.remove(ref);
            else if (method == "PIF.add_to_other_config" && purposes.contains(ref))
                answer = QJsonObject{{"api_error", QJsonArray{"MAP_DUPLICATE_KEY", "PIF", "other_config", ref, params.at(2)}}};
            else if (method == "PIF.add_to_other_config")
                purposes.insert(ref, params.at(3).toString());
            else if (method == "Async.PIF.reconfigure_ip")
                answer = "OpaqueRef:task";
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", ""}, {"error_info", QJsonArray()}};
            else if (method != "PIF.set_disallow_unplug" && method != "task.destroy")
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", {{"uuid", "pool"}, {"name_label", "pool"}, {"master", "OpaqueRef:host1"}});
        cache->Update(XenObjectType::Network, "OpaqueRef:net", {{"uuid", "net"}, {"PIFs", QVariantList{"OpaqueRef:pif1", "OpaqueRef:pif2", "OpaqueRef:pif3"}}});
        // The addresses are given out to the coordinator first, whatever its name is, then to the others in the order of their names
        const QMap<QString, QString> hosts{{"1", "web"}, {"2", "node10"}, {"3", "node2"}};
        for (const QString& n : hosts.keys())
        {
            cache->Update(XenObjectType::Host, "OpaqueRef:host" + n, {{"uuid", "host" + n}, {"name_label", hosts.value(n)}});
            cache->Update(XenObjectType::PIF, "OpaqueRef:pif" + n, {{"uuid", "pif" + n}, {"device", "eth1"}, {"host", "OpaqueRef:host" + n},
                {"network", "OpaqueRef:net"}, {"ip_configuration_mode", "None"}, {"IP", ""}, {"netmask", ""},
                {"currently_attached", true}, {"other_config", QVariantMap{{"management_purpose", "storage"}}}});
            if (onlyDns) // Addresses with gaps, and a server that uses DHCP
            {
                QVariantMap record = cache->ResolveObjectData(XenObjectType::PIF, "OpaqueRef:pif" + n);
                record["ip_configuration_mode"] = n == "3" ? "DHCP" : "Static";
                record["IP"] = n == "1" ? "10.0.0.9" : "10.0.0.2" + n;
                record["netmask"] = "255.255.0.0";
                record["gateway"] = "10.0.0.25" + n;
                cache->Update(XenObjectType::PIF, "OpaqueRef:pif" + n, record);
            }
        }
        const QSharedPointer<PIF> pif = cache->ResolveObject<PIF>("OpaqueRef:pif1");
        const QSharedPointer<Pool> pool = isPool ? cache->ResolveObject<Pool>("OpaqueRef:pool") : QSharedPointer<Pool>();

        // The cache only has the old settings, and they must not get into the call
        PifConfiguration configuration = PifConfiguration::FromRecord("OpaqueRef:pif1", {{"ip_configuration_mode", "Static"}, {"IP", "10.0.0.9"},
            {"netmask", "255.255.255.0"}, {"gateway", "10.0.0.1"}, {"DNS", "10.0.0.2"}, {"other_config", QVariantMap{{"management_purpose", "data"}}}});
        configuration.keepAddress = onlyDns;
        std::unique_ptr<AsyncOperation> action;
        if (newName.isEmpty() || onlyDns)
            action.reset(new ChangeNetworkingAction(&connection, pool, cache->ResolveObject<Host>("OpaqueRef:host1"), {configuration}, {}, "", "", false));
        else
            action.reset(new SetSecondaryManagementPurposeAction(&connection, pool, {{pif, newName}}));
        action->RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action->GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QCOMPARE(action->GetErrorMessage(), QString());
        QCOMPARE(action->GetState(), AsyncOperation::Completed);

        QMap<QString, QString> expected{{"OpaqueRef:pif1", newName.isEmpty() ? QString("data") : onlyDns ? QString("storage") : newName}};
        if (isPool && !onlyDns)
        {
            const QString name = expected.first();
            expected.insert("OpaqueRef:pif2", name);
            expected.insert("OpaqueRef:pif3", name);
        }
        QCOMPARE(purposes, expected);
        QStringList settings;
        for (const QJsonObject& request : api.recordedRequests())
        {
            if (request.value("method").toString() == "Async.PIF.reconfigure_ip")
            {
                QStringList values;
                for (const QJsonValue& value : request.value("params").toArray())
                    values.append(value.toString());
                settings.append(values.mid(1).join(' '));
            }
        }
        QStringList wanted;
        if (newName.isEmpty() && isPool)
        {
            wanted.append("OpaqueRef:pif2 Static 10.0.0.11 255.255.255.0 10.0.0.1 10.0.0.2");
            wanted.append("OpaqueRef:pif3 Static 10.0.0.10 255.255.255.0 10.0.0.1 10.0.0.2");
        }
        if (newName.isEmpty())
            wanted.append("OpaqueRef:pif1 Static 10.0.0.9 255.255.255.0 10.0.0.1 10.0.0.2");
        if (onlyDns)
            wanted = QStringList{"OpaqueRef:pif2 Static 10.0.0.22 255.255.0.0 10.0.0.252 10.0.0.2", "OpaqueRef:pif1 Static 10.0.0.9 255.255.0.0 10.0.0.251 10.0.0.2"};
        QCOMPARE(settings, wanted);
    }

    void newInterfaceGetsAFreeDevice()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        auto next = [cache](const QStringList& devices)
        {
            for (const QString& device : devices)
                cache->Update(XenObjectType::VIF, "vif" + device, {{"uuid", "vif" + device}, {"device", device}});
            cache->Update(XenObjectType::VM, "vm", {{"uuid", "vm"}, {"VIFs", devices.isEmpty() ? QStringList() : ("vif" + devices.join(",vif")).split(',')}});
            return VIF::GetDeviceId(cache->ResolveObject<VM>("vm"));
        };
        QCOMPARE(next({}), 0);
        QCOMPARE(next({"0", "1"}), 2);
        QCOMPARE(next({"0", "2"}), 1);
        QCOMPARE(next({"1", "10"}), 0);
    }

    void namedInterfacesCanBeBonded_data()
    {
        QTest::addColumn<QString>("bondName"); // What the server has given the new bond already
        QTest::addColumn<bool>("networkFails"); // The new network can't be shown
        QTest::newRow("bond without a name") << "" << false;
        QTest::newRow("bond with a name") << "storage" << false;
        QTest::newRow("network fails") << "" << true;
    }

    void namedInterfacesCanBeBonded()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(QString, bondName);
        QFETCH(bool, networkFails);

        QMutex mutex;
        QMap<QString, QString> names{{"p1", "storage"}, {"p2", "backup"}, {"v1", "vlan"}}; // v1 is a VLAN on p1
        if (!bondName.isEmpty())
            names.insert("b1", bondName);
        QStringList destroyed;
        QString result;
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            QMutexLocker locker(&mutex);
            const QString ref = params.at(1).toString();
            answer = "";
            if (networkFails && method == "network.remove_from_other_config")
                answer = QJsonObject{{"api_error", QJsonArray{"INTERNAL_ERROR", "no"}}};
            else if (method == "PIF.remove_from_other_config")
                names.remove(ref);
            else if (method == "PIF.add_to_other_config" && names.contains(ref))
                answer = QJsonObject{{"api_error", QJsonArray{"MAP_DUPLICATE_KEY", "PIF", "other_config", ref, params.at(2)}}};
            else if (method == "PIF.add_to_other_config")
                names.insert(ref, params.at(3).toString());
            else if (method.startsWith("Async."))
            {
                answer = "OpaqueRef:task";
                result = method == "Async.network.create" ? "net" : "bond";
                if (method.endsWith("destroy"))
                    destroyed.append(method);
            } else if (method == "network.destroy")
                destroyed.append(method);
            else if (method == "task.get_record")
                answer = QJsonObject{{"status", "success"}, {"progress", 1.0}, {"result", result}, {"error_info", QJsonArray()}};
            else if (method != "network.remove_from_other_config" && method != "task.destroy")
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"master", "host"}});
        cache->Update(XenObjectType::Host, "host", {{"uuid", "host"}, {"name_label", "host"}, {"PIFs", QVariantList{"p1", "p2", "b1", "v1"}}});
        for (const QString& ref : {QString("p1"), QString("p2"), QString("b1"), QString("v1")})
        {
            QVariantMap otherConfig;
            if (names.contains(ref))
                otherConfig.insert("management_purpose", names.value(ref));
            cache->Update(XenObjectType::PIF, ref, {{"uuid", ref}, {"device", ref == "v1" ? "p1" : ref}, {"host", "host"}, {"physical", ref.startsWith("p")}, {"VLAN", ref == "v1" ? 5 : -1},
                {"other_config", otherConfig}});
        }
        cache->Update(XenObjectType::Network, "net", {{"uuid", "net"}, {"PIFs", QVariantList{"b1"}}});
        cache->Update(XenObjectType::Bond, "bond", {{"uuid", "bond"}, {"master", "b1"}, {"slaves", QVariantList{"p1", "p2"}}, {"primary_slave", "p1"}});

        CreateBondAction action(&connection, "bond", {"p1", "p2"}, true, 1500, "active-backup", "");
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QCOMPARE(action.HasError(), networkFails);
        QCOMPARE(destroyed, networkFails ? QStringList{"network.destroy"} : QStringList());
        if (networkFails)
            return;
        QCOMPARE(names, (QMap<QString, QString>{{"b1", "backup"}, {"v1", "vlan"}})); // An interface has one name, the last one is kept like in XenCenter
    }

    void managementCanSwapNetworks_data()
    {
        QTest::addColumn<bool>("isPool");
        QTest::addColumn<bool>("swap"); // The old management interface stays in use, as a secondary one
        QTest::addColumn<QString>("trouble");
        QTest::addColumn<QStringList>("wanted");
        QTest::newRow("move, server") << false << false << "" << QStringList{
            "ip s1 Static 10.0.0.1", "move s1", "ip m1 None "};
        QTest::newRow("swap, server") << false << true << "" << QStringList{
            "ip s1 Static 10.0.0.1", "move s1", "ip m1 Static 10.1.0.1"};
        QTest::newRow("move, pool") << true << false << "" << QStringList{
            "ip s2 Static 10.0.0.2", "ip s1 Static 10.0.0.1", "move all to netS", "ip m2 None ", "ip m1 None ", "ip x2 None ", "ip x1 None "};
        QTest::newRow("swap, pool") << true << true << "" << QStringList{
            "ip s2 Static 10.0.0.2", "ip s1 Static 10.0.0.1", "move all to netS", "ip m2 Static 10.1.0.2", "ip m1 Static 10.1.0.1", "ip x2 None ", "ip x1 None "};
        QTest::newRow("move, pool that has to do it server by server") << true << false << "restricted" << QStringList{
            "ip s2 Static 10.0.0.2", "ip s1 Static 10.0.0.1", "move s2", "ip m2 None ", "move s1", "ip m1 None ", "ip x2 None ", "ip x1 None "};
        // Management must not be moved server by server instead
        QTest::newRow("refused, pool") << true << false << "refused" << QStringList{"ip s2 Static 10.0.0.2", "ip s1 Static 10.0.0.1", "move all to netS"};
        QTest::newRow("cancelled, pool") << true << false << "cancelled" << QStringList{"ip s2 Static 10.0.0.2", "ip s1 Static 10.0.0.1", "move all to netS"};
    }

    void managementCanSwapNetworks()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        QFETCH(bool, isPool);
        QFETCH(bool, swap);
        QFETCH(QString, trouble);
        QFETCH(QStringList, wanted);

        XenConnection connection;
        XenCache* cache = connection.GetCache();
        QMutex mutex;
        QStringList calls;
        bool cancelled = false;
        QMap<QString, QString> names{{"s1", "storage"}, {"s2", "storage"}, {"x1", "other"}, {"x2", "other"}};
        TransportTestServer api(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                {TransportTestServer::Login});
        api.setKeepAlive();
        api.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            QMutexLocker locker(&mutex);
            const QString ref = params.at(1).toString();
            answer = "";
            if (method == "PIF.remove_from_other_config")
                names.remove(ref);
            else if (method == "PIF.add_to_other_config" && !names.contains(ref))
                names.insert(ref, params.at(3).toString());
            else if (method.startsWith("Async."))
            {
                if (method == "Async.PIF.reconfigure_ip")
                    calls.append(QStringList{"ip", ref, params.at(2).toString(), params.at(3).toString()}.join(' '));
                else if (method == "Async.host.management_reconfigure")
                    calls.append("move " + ref);
                else if (method == "Async.pool.management_reconfigure")
                    calls.append("move all to " + ref);
                else
                    calls.append(method);
                answer = "OpaqueRef:task";
                if (trouble == "refused" && method == "Async.pool.management_reconfigure")
                    answer = QJsonObject{{"api_error", QJsonArray{"PIF_NOT_PRESENT", "host2", "netS"}}};
            } else if (method == "task.get_record")
            {
                const bool isMove = calls.last() == "move all to netS";
                const char* status = trouble != "cancelled" || !isMove ? "success" : cancelled ? "cancelled" : "pending";
                answer = QJsonObject{{"status", status}, {"progress", 1.0}, {"result", ""}, {"error_info", QJsonArray()}};
            } else if (method == "task.cancel")
                cancelled = true;
            else if (method != "PIF.set_disallow_unplug" && method != "task.destroy")
                return false;
            return true;
        });
        const int port = api.startListening();
        QVERIFY(port > 0);
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });

        const QStringList numbers = isPool ? QStringList{"1", "2"} : QStringList{"1"};
        cache->Update(XenObjectType::Pool, "pool", {{"uuid", "pool"}, {"name_label", "pool"}, {"master", "host1"}});
        for (const QString& kind : {QString("m"), QString("s"), QString("x")})
        {
            QVariantList pifs;
            for (const QString& n : numbers)
            {
                pifs.append(kind + n);
                cache->Update(XenObjectType::PIF, kind + n, {{"uuid", kind + n}, {"device", "eth"}, {"host", "host" + n}, {"network", "net" + kind.toUpper()},
                    {"management", kind == "m"}, {"ip_configuration_mode", "Static"}, {"IP", (kind == "m" ? "10.0.0." : "10.1.0.") + n}, {"currently_attached", true},
                    {"other_config", kind == "m" ? QVariantMap() : QVariantMap{{"management_purpose", names.value(kind + n)}}}});
            }
            cache->Update(XenObjectType::Network, "net" + kind.toUpper(), {{"uuid", "net" + kind}, {"PIFs", pifs}});
        }
        for (const QString& n : numbers)
        {
            cache->Update(XenObjectType::Host, "host" + n, {{"uuid", "host" + n}, {"name_label", "host" + n}, {"metrics", "metrics" + n},
                {"license_params", QVariantMap{{"restrict_management_on_vlan", trouble == "restricted" ? "true" : "false"}}}});
            cache->Update(XenObjectType::HostMetrics, "metrics" + n, {{"uuid", "metrics" + n}, {"live", false}});
        }
        QTimer recovery; // The action waits until the members were away and are back
        connect(&recovery, &QTimer::timeout, [&]()
        {
            QMutexLocker locker(&mutex);
            if (calls.contains("move all to netS"))
                cache->Update(XenObjectType::HostMetrics, "metrics2", {{"uuid", "metrics2"}, {"live", true}});
        });
        recovery.start(500);

        // The dialog puts the management interface last
        QList<PifConfiguration> configurations;
        if (swap)
            configurations.append(PifConfiguration::FromRecord("m1", {{"ip_configuration_mode", "Static"}, {"IP", "10.1.0.1"}, {"netmask", "255.255.255.0"},
                {"other_config", QVariantMap{{"management_purpose", "storage"}}}}));
        configurations.append(PifConfiguration::FromRecord("s1", {{"ip_configuration_mode", "Static"}, {"IP", "10.0.0.1"}, {"netmask", "255.255.255.0"}}));
        ChangeNetworkingAction action(&connection, isPool ? cache->ResolveObject<Pool>("pool") : QSharedPointer<Pool>(), cache->ResolveObject<Host>("host1"),
                                      configurations, isPool ? QStringList{"x1"} : QStringList(), "s1", "m1", false);
        action.RunAsync();
        if (trouble == "cancelled")
        {
            QTRY_VERIFY_WITH_TIMEOUT([&]() { QMutexLocker locker(&mutex); return calls.contains("move all to netS"); }(), 10000);
            action.Cancel();
        }
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 15000);
        QThreadPool::globalInstance()->waitForDone(5000);
        QCOMPARE(calls, wanted);
        if (trouble == "refused" || trouble == "cancelled")
        {
            QCOMPARE(action.GetState(), trouble == "refused" ? AsyncOperation::Failed : AsyncOperation::Cancelled);
            QCOMPARE(action.GetErrorMessage().isEmpty(), trouble == "cancelled");
            return;
        }
        QCOMPARE(action.GetErrorMessage(), QString());
        QMap<QString, QString> wantedNames;
        for (const QString& n : numbers)
        {
            if (swap)
                wantedNames.insert("m" + n, "storage");
        }
        if (!isPool)
        {
            wantedNames.insert("x1", "other");
            wantedNames.insert("x2", "other");
            wantedNames.insert("s2", "storage");
        }
        QCOMPARE(names, wantedNames);
    }

    void userMayLookAtACertificateForLong()
    {
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        const int port = server.startListening();
        QVERIFY(port > 0);

        XenCertificateManager* certificates = XenCertificateManager::instance();
        const QHash<QString, QString> known = certificates->GetKnownServers();
        certificates->SetKnownServers({});
        std::atomic<int> questions{0};
        certificates->SetPromptHandler([&questions](XenCertificateManager::CertificatePrompt, const QSslCertificate&, const QString&, bool)
        {
            ++questions;
            QThread::msleep(1500); // Longer than the connection timeout
            XenCertificateManager::PromptResult result;
            result.accept = true;
            return result;
        });
        QCoreApplication::instance()->setProperty("ConnectionTimeoutMs", 1000);
        const auto restore = qScopeGuard([&]()
        {
            QCoreApplication::instance()->setProperty("ConnectionTimeoutMs", QVariant());
            certificates->SetPromptHandler(nullptr);
            certificates->SetKnownServers(known);
        });

        // The question must not use up the attempt
        XenConnection connection;
        QSignalSpy failed(&connection, &XenConnection::Error);
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "root", "test"));
        QVERIFY(connection.WaitForTransport());
        QCOMPARE(questions.load(), 1);
        QCOMPARE(failed.count(), 0);

        // Giving up while the question is open has to wait for the answer, not kill the thread that asks
        certificates->SetKnownServers({});
        {
            XenConnection impatient;
            QVERIFY(impatient.ConnectToHost("127.0.0.1", port, "root", "test"));
            QTRY_COMPARE_WITH_TIMEOUT(questions.load(), 2, 5000);
        }
        certificates->SetKnownServers({});
        XenConnection after;
        QVERIFY(after.ConnectToHost("127.0.0.1", port, "root", "test"));
        QVERIFY(after.WaitForTransport());
        QCOMPARE(questions.load(), 3);
    }

    void refusedCertificateEndsTheAttempt()
    {
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login});
        const int port = server.startListening();
        QVERIFY(port > 0);

        XenCertificateManager* certificates = XenCertificateManager::instance();
        const QHash<QString, QString> known = certificates->GetKnownServers();
        certificates->SetKnownServers({});
        std::atomic<int> questions{0};
        certificates->SetPromptHandler([&questions](XenCertificateManager::CertificatePrompt, const QSslCertificate&, const QString&, bool)
        {
            ++questions;
            return XenCertificateManager::PromptResult();
        });
        const auto restore = qScopeGuard([&]()
        {
            certificates->SetPromptHandler(nullptr);
            certificates->SetKnownServers(known);
        });

        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        QSignalSpy closed(&connection, &XenConnection::ConnectionClosed);
        connection.BeginConnect(false);
        QTRY_VERIFY_WITH_TIMEOUT(!connection.InProgress(), 10000);
        QCOMPARE(questions.load(), 1);
        QCOMPARE(results.count(), 0); // The user knows, so there is no message
        QCOMPARE(closed.count(), 1);

        // Trying again asks again
        connection.BeginConnect(false);
        QTRY_VERIFY_WITH_TIMEOUT(!connection.InProgress(), 10000);
        QCOMPARE(questions.load(), 2);
    }

    void removedConnectionOutlivesItsConnectThread_data()
    {
        QTest::addColumn<bool>("destroyAtOnce");
        QTest::newRow("removed from the list") << false;
        QTest::newRow("destroyed") << true;
    }

    void removedConnectionOutlivesItsConnectThread()
    {
        QFETCH(bool, destroyAtOnce);
        std::atomic<bool> loggingIn{false};
        std::atomic<int> logouts{0};
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {});
        server.setHandler([&](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            answer = QJsonValue(QJsonValue::Null);
            if (method == "session.login_with_password")
            {
                loggingIn = true;
                QThread::msleep(1500);
                answer = "OpaqueRef:session";
            } else if (method == "session.logout")
                ++logouts;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);

        QPointer<XenConnection> connection(new XenConnection);
        connection->SetHostname("127.0.0.1");
        connection->SetPort(port);
        connection->SetUsername("root");
        connection->SetPassword("test");
        QSignalSpy results(connection.data(), &XenConnection::ConnectionResult);
        connection->BeginConnect(false);
        QTRY_VERIFY_WITH_TIMEOUT(loggingIn, 10000);

        // The user cancels and removes the server while it still thinks about the login
        QElapsedTimer blocked;
        blocked.start();
        connection->EndConnect();
        if (destroyAtOnce)
        {
            delete connection.data();
        } else
        {
            connection->DeleteLaterWhenIdle();
            QVERIFY(blocked.elapsed() < 500);
            QTest::qWait(200);
            QVERIFY(connection);
            QTRY_VERIFY_WITH_TIMEOUT(!connection, 10000);
        }
        QCOMPARE(results.count(), 0);
        QCOMPARE(logouts.load(), 1); // Nobody else would end this session
    }

    void missingEventConnectionIsALostConnection()
    {
        std::unique_ptr<TransportTestServer> server(new TransportTestServer(QFINDTESTDATA("transport-testdata/server-cert.pem"),
            QFINDTESTDATA("transport-testdata/server-key.pem"), {TransportTestServer::Login}));
        const int port = server->startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "root", "test"));
        QVERIFY(connection.WaitForTransport());
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("root", "test"));
        session.SetOwnsSessionToken(false);

        // Nobody answers when the poller opens its own connection
        server.reset();
        EventPoller poller;
        QSignalSpy lost(&poller, &EventPoller::connectionLost);
        poller.Initialize(&session);
        poller.Start({"*"}, "1");
        QCOMPARE(lost.count(), 1);
        QVERIFY(!poller.IsRunning());
    }

    void disconnectingRightAfterConnectingIsSafe()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        for (int i = 0; i < 5; ++i)
        {
            connection.BeginConnect(false);
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
            QCOMPARE(results.takeFirst().at(0).toBool(), true);
            QTest::qWait(i * 5); // The poller is still opening its own connection
            connection.EndConnect();
            QTRY_VERIFY_WITH_TIMEOUT(!connection.InProgress(), 5000);
            QTest::qWait(100);
        }
    }

    void longCallsAreNotGivenUp()
    {
        std::atomic<bool> working{false};
        std::atomic<int> thinkMs{800};
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"),
                                   {TransportTestServer::Login});
        server.setKeepAlive();
        server.setHandler([&](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            if (method != "SR.create")
                return false;
            working = true;
            for (int i = 0; i < thinkMs / 50; ++i)
                QThread::msleep(50);
            answer = "OpaqueRef:sr";
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "root", "test"));
        QVERIFY(connection.WaitForTransport());
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("root", "test"));
        session.SetOwnsSessionToken(false);
        QVERIFY(XenAPI::Session::STANDARD_TIMEOUT_MS >= 60 * 60 * 1000);

        // The answer is waited for in short steps, which must not end the wait
        const QString request = R"({"jsonrpc":"2.0","id":7,"method":"SR.create","params":[]})";
        QVERIFY(session.SendApiRequest(request).contains("OpaqueRef:sr"));

        session.SetRequestTimeout(300);
        QElapsedTimer timer;
        timer.start();
        QVERIFY_EXCEPTION_THROWN(session.SendApiRequest(request), Failure);
        QVERIFY(timer.elapsed() < 700);

        // Closing the connection doesn't wait for the server
        QTest::qWait(700);
        session.SetRequestTimeout(XenAPI::Session::STANDARD_TIMEOUT_MS);
        thinkMs = 2500;
        working = false;
        std::atomic<bool> gaveUp{false};
        std::unique_ptr<QThread> action(QThread::create([&]()
        {
            try { session.SendApiRequest(request); } catch (const std::exception&) { gaveUp = true; }
        }));
        action->start();
        QTRY_VERIFY_WITH_TIMEOUT(working, 5000);
        timer.start();
        connection.DisconnectTransport();
        QVERIFY(timer.elapsed() < 1200);
        QVERIFY(action->wait(1000));
        QVERIFY(gaveUp);
    }

    void failedConnectionCanBeTriedAgain_data()
    {
        QTest::addColumn<bool>("breakSync");
        QTest::newRow("no answer to the login") << false;
        QTest::newRow("lost during the first synchronization") << true;
    }

    void failedConnectionCanBeTriedAgain()
    {
        QFETCH(bool, breakSync);
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);

        pool.mode = breakSync ? FakePool::Working : FakePool::Dead;
        pool.breakSync = breakSync;
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.takeFirst().at(0).toBool(), false);
        QVERIFY(!connection.InProgress());
        QVERIFY(!connection.IsReconnectPending());

        pool.mode = FakePool::Working;
        pool.breakSync = false;
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.takeFirst().at(0).toBool(), true);
        QVERIFY(connection.IsConnected());
        QTRY_VERIFY_WITH_TIMEOUT(pool.polls > 0, 15000);
        connection.EndConnect();
        QVERIFY(!connection.InProgress());
    }

    void waitingForEventsCanBeInterrupted()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        pool.quietMs = 5000;
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "root", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("root", "test"));
        session.SetOwnsSessionToken(false);

        QThread thread;
        thread.start();
        auto* poller = new EventPoller();
        poller->moveToThread(&thread);
        QMetaObject::invokeMethod(poller, [poller, &session]()
        {
            poller->Initialize(&session);
            poller->Start({"*"}, "1");
        }, Qt::QueuedConnection);
        const bool waiting = QTest::qWaitFor([&pool]() { return pool.polls > 0; }, 10000);
        QElapsedTimer timer;
        timer.start();
        poller->Interrupt();
        poller->deleteLater();
        thread.quit();
        thread.wait();
        QVERIFY(waiting);
        QVERIFY2(timer.elapsed() < 3000, qPrintable(QString::number(timer.elapsed())));
    }

    void onlyAWrongPasswordIsAskedForAgain_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<bool>("prompt");
        QTest::addColumn<int>("questions");
        QTest::addColumn<int>("logins");
        QTest::newRow("wrong password") << "SESSION_AUTHENTICATION_FAILED" << true << 1 << 1;
        QTest::newRow("wrong password, nobody to ask") << "SESSION_AUTHENTICATION_FAILED" << false << 0 << 1;
        QTest::newRow("no role") << "RBAC_PERMISSION_DENIED" << true << 0 << 1;
        QTest::newRow("still booting") << "HOST_STILL_BOOTING" << true << 0 << 3;
    }

    void onlyAWrongPasswordIsAskedForAgain()
    {
        QFETCH(QString, error);
        QFETCH(bool, prompt);
        QFETCH(int, questions);
        QFETCH(int, logins);

        std::atomic<int> asked{0}, tried{0};
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {});
        server.setHandler([&](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            answer = QJsonValue(QJsonValue::Null);
            if (method == "session.login_with_password")
            {
                ++tried;
                answer = QJsonObject{{"api_error", QJsonArray{error}}};
            }
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        QSignalSpy closed(&connection, &XenConnection::ConnectionClosed);

        // Whoever is asked cancels
        connection.BeginConnect(false, prompt ? XenConnection::PasswordPrompt([&asked](QString*, QString*)
        {
            ++asked;
            return false;
        }) : XenConnection::PasswordPrompt());
        QTRY_VERIFY_WITH_TIMEOUT(!connection.InProgress(), 20000);
        QCOMPARE(asked.load(), questions);
        QCOMPARE(tried.load(), logins);
        if (questions > 0)
        {
            QCOMPARE(closed.count(), 1);
            QCOMPARE(results.count(), 0);
        } else
        {
            QCOMPARE(results.count(), 1);
            QCOMPARE(results.first().at(0).toBool(), false);
            QCOMPARE(connection.GetLastFailureDescription().value(0), error);
        }
    }

    void onlyOnePasswordPromptIsOpenAtATime()
    {
        // After Connect All many connections may want to ask at once
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {});
        std::atomic<int> logins{0};
        server.setHandler([&](const QString& method, const QJsonArray&, QJsonValue& answer)
        {
            answer = QJsonObject{{"api_error", QJsonArray{"SESSION_AUTHENTICATION_FAILED"}}};
            if (method == "session.login_with_password")
                ++logins;
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);

        std::atomic<int> open{0}, asked{0};
        std::atomic<bool> overlapped{false}, answer{false};
        XenConnection connections[3];
        for (XenConnection& connection : connections)
        {
            connection.SetHostname("127.0.0.1");
            connection.SetPort(port);
            connection.BeginConnect(false, [&](QString*, QString*)
            {
                ++asked;
                if (++open > 1)
                    overlapped = true;
                while (!answer)
                    QThread::msleep(5);
                QThread::msleep(100);
                --open;
                return false;
            });
        }
        QTRY_VERIFY_WITH_TIMEOUT(logins == 3 && asked > 0, 10000);
        QTest::qWait(300); // For the others to get to their question

        // Whoever is ended while waiting for its turn isn't asked for any more
        for (XenConnection& connection : connections)
            connection.EndConnect();
        answer = true;
        QTest::qWait(500);
        QCOMPARE(asked.load(), 1);
        QVERIFY(!overlapped);
    }

    void otherCredentialsFromThePromptAreUsed()
    {
        QMutex mutex;
        QStringList tried;
        TransportTestServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"), {});
        server.setHandler([&](const QString& method, const QJsonArray& params, QJsonValue& answer)
        {
            answer = QJsonValue(QJsonValue::Null);
            if (method == "session.login_with_password")
            {
                const QString user = params.at(0).toString() + "/" + params.at(1).toString();
                QMutexLocker locker(&mutex);
                tried.append(user);
                if (user == "admin/right")
                    answer = "OpaqueRef:session";
                else
                    answer = QJsonObject{{"api_error", QJsonArray{"SESSION_AUTHENTICATION_FAILED"}}};
            } else if (method == "event.from")
            {
                QThread::msleep(200);
                answer = QJsonObject{{"events", QJsonArray()}, {"token", "1"}};
            } else if (method.endsWith("get_all_records"))
                answer = QJsonObject();
            return true;
        });
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("rot");
        connection.SetPassword("wrong");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);

        // First only the user name is corrected, then the password. Each question starts with the last answer.
        QStringList shown;
        connection.BeginConnect(false, [&](QString* username, QString* password)
        {
            shown.append(*username + "/" + *password + " " + connection.GetUsername());
            *username = "admin";
            if (shown.size() > 1)
                *password = "right";
            return shown.size() < 5;
        });
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.first().at(0).toBool(), true);
        QCOMPARE(shown, QStringList({"rot/wrong rot", "admin/wrong admin"}));
        {
            QMutexLocker locker(&mutex);
            QCOMPARE(tried.mid(0, 3), QStringList({"rot/wrong", "admin/wrong", "admin/right"}));
        }
        QCOMPARE(connection.GetUsername(), QString("admin"));
        QCOMPARE(connection.GetPassword(), QString("right"));
        connection.EndConnect();
    }

    void lostCoordinatorIsSearchedOnTheOtherMembers()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.takeFirst().at(0).toBool(), true);
        QTRY_VERIFY_WITH_TIMEOUT(pool.polls > 0, 15000);

        // HA is on, so the other member is asked first
        pool.mode = FakePool::Dead;
        connection.HandleHeartbeatConnectionLost();
        QVERIFY(connection.IsFindingNewCoordinator());
        QTimer* timer = pendingAttempt(connection);
        QVERIFY(timer);
        timer->start(0);
        QTRY_VERIFY_WITH_TIMEOUT(connection.InProgress(), 5000);
        QCOMPARE(connection.GetHostname(), QString("127.1"));

        // It doesn't answer: from the start again, without bothering the user
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsReconnectPending() && !connection.InProgress(), 20000);
        QCOMPARE(results.count(), 0);
        pool.mode = FakePool::Booting;
        timer->start(0);
        QTRY_VERIFY_WITH_TIMEOUT(connection.InProgress(), 5000);
        QCOMPARE(connection.GetHostname(), QString("127.0.0.1"));

        // It is only starting: on to the next one, which knows the coordinator
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsReconnectPending() && !connection.InProgress(), 20000);
        QCOMPARE(results.count(), 0);
        pool.mode = FakePool::Supporter;
        pool.polls = 0;
        timer->start(0);
        QTRY_VERIFY_WITH_TIMEOUT(connection.GetHostname() == "127.1", 5000);
        connect(&connection, &XenConnection::ConnectionReconnecting, &connection, [&]()
        {
            if (connection.GetHostname() == "127.0.0.1")
                pool.mode = FakePool::Working;
        });
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.takeFirst().at(0).toBool(), true);
        QCOMPARE(connection.GetHostname(), QString("127.0.0.1"));
        QVERIFY(connection.IsConnected());
        QVERIFY(!connection.IsReconnectPending());
        QTRY_VERIFY_WITH_TIMEOUT(pool.polls > 0, 15000);
        connection.EndConnect();
    }

    void searchForTheCoordinatorEnds()
    {
        FakePool pool(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = pool.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        connection.SetHostname("127.0.0.1");
        connection.SetPort(port);
        connection.SetUsername("root");
        connection.SetPassword("test");
        QSignalSpy results(&connection, &XenConnection::ConnectionResult);
        connection.BeginConnect(false);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 20000);
        QCOMPARE(results.takeFirst().at(0).toBool(), true);
        QTRY_VERIFY_WITH_TIMEOUT(pool.polls > 0, 15000);

        pool.mode = FakePool::Dead;
        connection.HandleHeartbeatConnectionLost();
        QTimer* timer = pendingAttempt(connection);
        QVERIFY(timer);
        connection.SetFindingNewCoordinatorStartedAt(QDateTime::currentDateTimeUtc().addSecs(-7 * 60));
        pool.logins = 0;
        timer->start(0);

        // The other member, then the old coordinator a last time, and only then the user hears of it
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 30000);
        QCOMPARE(results.takeFirst().at(0).toBool(), false);
        QCOMPARE(connection.GetHostname(), QString("127.0.0.1"));
        QVERIFY(pool.logins >= 2);
        QVERIFY(!connection.InProgress());
        QVERIFY(!connection.IsReconnectPending());
        QVERIFY(!connection.IsFindingNewCoordinator());
    }

    void downloadedFileIsCompleteOrGone_data()
    {
        QTest::addColumn<bool>("diskFull");
        QTest::newRow("complete") << false;
#ifdef Q_OS_UNIX
        QTest::newRow("disk full") << true;
#endif
    }

    void downloadedFileIsCompleteOrGone()
    {
        QFETCH(bool, diskFull);

        QByteArray content;
        for (int i = 0; content.size() < 8 * 1024 * 1024; ++i)
            content += QByteArray::number(i) + '\n';

        QSemaphore ready;
        std::atomic<int> port{0};
        std::unique_ptr<QThread> server(QThread::create([&]()
        {
            QTcpServer listener;
            if (listener.listen(QHostAddress::LocalHost, 0))
                port = listener.serverPort();
            ready.release();
            if (!listener.waitForNewConnection(10000))
                return;
            QTcpSocket* socket = listener.nextPendingConnection();
            socket->waitForReadyRead(5000);
            socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                          QByteArray::number(content.size()) + "\r\n\r\n");
            for (int at = 0; at < content.size() && socket->state() == QAbstractSocket::ConnectedState; at += 65536)
            {
                socket->write(content.mid(at, 65536));
                while (socket->bytesToWrite() > 0 && socket->waitForBytesWritten(5000)) {}
            }
            socket->disconnectFromHost();
            if (socket->state() != QAbstractSocket::UnconnectedState)
                socket->waitForDisconnected(5000);
        }));
        server->start();
        const auto stopServer = qScopeGuard([&server]() { server->wait(); });
        QVERIFY(ready.tryAcquire(1, 5000));
        QVERIFY(port > 0);

        QTemporaryDir directory;
        const QString path = directory.filePath("disk.vhd");
#ifdef Q_OS_UNIX
        // Writing beyond this size fails, like on a full disk
        rlimit unlimited{};
        QCOMPARE(getrlimit(RLIMIT_FSIZE, &unlimited), 0);
        const auto oldHandler = std::signal(SIGXFSZ, SIG_IGN);
        const auto restore = qScopeGuard([&]()
        {
            setrlimit(RLIMIT_FSIZE, &unlimited);
            std::signal(SIGXFSZ, oldHandler);
        });
        if (diskFull)
        {
            rlimit limited = unlimited;
            limited.rlim_cur = 4 * 1024 * 1024;
            QCOMPARE(setrlimit(RLIMIT_FSIZE, &limited), 0);
        }
#endif

        // Like the import wizard: the action belongs to this thread, whose event loop is running
        DownloadFileAction action(QUrl(QString("http://127.0.0.1:%1/disk.vhd").arg(port.load())), path);
        std::atomic<bool> described{false};
        connect(&action, &AsyncOperation::descriptionChanged, &action, [&described](const QString& text) { described = described || text.contains("Downloading disk.vhd ("); }, Qt::DirectConnection);
        action.RunAsync();
        QTRY_VERIFY_WITH_TIMEOUT(action.GetState() > AsyncOperation::Running, 20000);
        QThreadPool::globalInstance()->waitForDone(5000);

        QCOMPARE(action.GetState(), diskFull ? AsyncOperation::Failed : AsyncOperation::Completed);
        QVERIFY(described);
        QFile file(path);
        QCOMPARE(file.exists(), !diskFull);
        if (diskFull)
        {
            QVERIFY2(action.GetErrorMessage().contains(path), qPrintable(action.GetErrorMessage()));
        } else
        {
            QVERIFY(file.open(QIODevice::ReadOnly));
            QVERIFY(file.readAll() == content);
        }
    }

    void disasterRecovery()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        DrServer server(QFINDTESTDATA("transport-testdata/server-cert.pem"), QFINDTESTDATA("transport-testdata/server-key.pem"));
        const int port = server.api.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected() && connection.IsConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        server.fillCache(connection.GetCache());

        // Find the mirrored storage. One device has something else on it, and one is listed twice
        DrFindSrsAction find(&connection, "lvmohba");
        find.RunSync(&session);
        QVERIFY2(find.IsCompleted(), qPrintable(find.GetErrorMessage()));
        QCOMPARE(find.GetDevices().size(), 2);
        const DrDevice data = find.GetDevices().first();
        QCOMPARE(data.deviceConfig.value("SCSIid").toString(), QString("scsi-data"));
        QCOMPARE(data.srs.first().uuid, QString("u-data"));
        QVERIFY(data.srs.first().hasMetadata);
        QVERIFY(!find.GetDevices().last().srs.first().hasMetadata);

        // Attach the one with the configuration, and read that
        DrTaskCreateAction attach(&connection, data);
        attach.RunSync(&session);
        QVERIFY2(attach.IsCompleted(), qPrintable(attach.GetErrorMessage()));
        QVERIFY(attach.GetTaskRef().startsWith("OpaqueRef:dr"));
        QCOMPARE(attach.GetIntroducedSrRefs(), QStringList{"OpaqueRef:sr-data"});
        DrLoadMetadataAction load(&connection, {"u-data"});
        load.RunSync(&session);
        QVERIFY2(load.IsCompleted(), qPrintable(load.GetErrorMessage()));
        QCOMPARE(load.GetPools().size(), 1);
        const DrPoolMetadata primary = load.GetPools().first();
        QCOMPARE(primary.poolName, QString("Primary"));
        QStringList titles;
        for (const DrObject& object : primary.GetRecoverables())
            titles << object.GetTitle();
        QCOMPARE(titles.join(", "), QString("vApp 'shop', VM 'mail'")); // Not the template, the snapshot and dom0
        QCOMPARE(primary.GetApplianceVMs(primary.appliances.first()).size(), 2);

        const auto problems = [&](DrWizardType type)
        {
            server.fillCache(connection.GetCache());
            DrPrecheckAction check(&connection, type, {primary});
            check.RunSync(&session);
            QStringList result{check.IsCompleted() ? "" : check.GetErrorMessage()};
            for (const DrCheckResult& row : check.GetResults())
            {
                if (row.problem != DrCheckResult::None)
                    result << QString("%1: %2%3").arg(row.title, row.text, row.IsFixable() ? "" : row.IsProblem() ? " (unfixable)" : " (warning)");
            }
            return result.join('\n').mid(1);
        };
        QCOMPARE(problems(DrWizardType::Failover), QString("VM 'mail': Missing SR 'mails'"));

        // The pool knows the SR, but it is not attached. The server names it by its own reference then
        server.attach("mails");
        for (const QString& host : {"h1", "h2"})
            server.set("pbd", "OpaqueRef:pbd-mails-" + host, {{"currently_attached", false}});
        QCOMPARE(problems(DrWizardType::Failover), QString("VM 'mail': Not attached: 'mails'"));
        for (const QString& host : {"h1", "h2"})
            server.set("pbd", "OpaqueRef:pbd-mails-" + host, {{"currently_attached", true}});
        QCOMPARE(problems(DrWizardType::Failover), QString());

        // What is there already
        const auto existing = [&](const QString& name, int version, const QString& powerState)
        {
            server.set("vm", "OpaqueRef:old-" + name, {{"uuid", "u-" + name}, {"name_label", name}, {"version", version}, {"power_state", powerState}, {"snapshots", QJsonArray()}});
        };
        server.set("pool", "OpaqueRef:pool", {{"ha_enabled", true}});
        existing("mail", 4, "Halted");
        existing("web", 4, "Running");
        QCOMPARE(problems(DrWizardType::DryRun), QString("HA on pool Secondary: Enabled\nvApp 'shop': Is running on pool 'Secondary'\n"
                                                         "VM 'mail': Already exists on pool Secondary. It will be replaced, and then deleted at the end of the test. (warning)"));
        server.set("pool", "OpaqueRef:pool", {{"ha_enabled", false}});
        existing("mail", 5, "Running");
        existing("web", 6, "Running");
        QCOMPARE(problems(DrWizardType::Failover), QString("vApp 'shop': Newer versions of its VMs already exist on pool Secondary\n"
                                                           "VM 'mail': Newer version already exists on pool Secondary"));
        server.takeCalls();
        DrDestroyVmsAction clear(&connection, {"u-mail", "u-web", "u-nobody"}, {});
        clear.RunSync(&session);
        QVERIFY2(clear.IsCompleted(), qPrintable(clear.GetErrorMessage()));
        QCOMPARE(server.takeCalls().join(", "), QString("VM.hard_shutdown OpaqueRef:old-mail, VM.destroy OpaqueRef:old-mail, VM.hard_shutdown OpaqueRef:old-web, VM.destroy OpaqueRef:old-web"));
        QCOMPARE(problems(DrWizardType::Failover), QString());

        // One that can't be recovered doesn't stop the others
        const auto recover = [&]()
        {
            DrRecoverAction action(&connection, primary);
            QStringList events;
            QObject::connect(&action, &DrRecoverAction::ObjectStarted, &action, [&](const QString& ref) { events << "start " + ref; }, Qt::DirectConnection);
            QObject::connect(&action, &DrRecoverAction::ObjectFinished, &action, [&](const QString& ref, const QString& error) { events << (error.isEmpty() ? "done " : "failed ") + ref; }, Qt::DirectConnection);
            action.RunSync(&session);
            events << (action.IsCompleted() ? "completed" : "failed");
            return events.join(", ");
        };
        server.failures["recover OpaqueRef:Pshop"] = QJsonArray{"INTERNAL_ERROR", "no"};
        QCOMPARE(recover(), QString("start OpaqueRef:Pshop, failed OpaqueRef:Pshop, start OpaqueRef:Pmail, done OpaqueRef:Pmail, failed"));
        server.failures.clear();
        QCOMPARE(recover(), QString("start OpaqueRef:Pshop, done OpaqueRef:Pshop, start OpaqueRef:Pmail, done OpaqueRef:Pmail, completed"));
        QCOMPARE(server.state(), QString("sr data, sr mails, vm_appliance shop, vm snap Suspended, vm db Suspended, vm mail Halted, vm web Halted"));

        // Start it as in a test, and clean up. The disks and the images of the suspended VMs are left alone
        server.fillCache(connection.GetCache());
        DrStartAction start(&connection, {"u-mail"}, {"u-shop"}, true, nullptr, nullptr);
        start.RunSync(&session);
        QVERIFY2(start.IsCompleted(), qPrintable(start.GetErrorMessage()));
        QCOMPARE(server.takeCalls().filter("start").size(), 2);
        DrTaskDestroyAction detach(&connection, attach.GetTaskRef(), "data");
        detach.RunSync(&session);
        QVERIFY(detach.IsCompleted());
        QVERIFY(server.state().contains("sr data")); // Because a VM uses it
        DrDestroyVmsAction destroy(&connection, {"u-mail"}, {"u-shop"});
        destroy.RunSync(&session);
        QVERIFY2(destroy.IsCompleted(), qPrintable(destroy.GetErrorMessage()));
        const QStringList destroyed = server.takeCalls();
        QCOMPARE(destroyed.filter("VM.hard_shutdown").size(), 3); // Paused ones
        QVERIFY(destroyed.contains("VM.power_state_reset OpaqueRef:snap"));
        DrForgetSrsAction forget(&connection, {"OpaqueRef:sr-data", "OpaqueRef:sr-gone"});
        forget.RunSync(&session);
        QVERIFY2(forget.IsCompleted(), qPrintable(forget.GetErrorMessage()));
        QCOMPARE(server.takeCalls().join(", "), QString("PBD.unplug OpaqueRef:pbd-data-h2, PBD.unplug OpaqueRef:pbd-data-h1, SR.forget OpaqueRef:sr-data"));
        QCOMPARE(server.state(), QString("sr mails"));

        // A configuration that can't be read is reported, and one that the pool writes to is left out
        server.attach("data");
        server.failures["VDI.open_database"] = QJsonArray{"COULD_NOT_IMPORT_DATABASE", "too old"};
        DrLoadMetadataAction broken(&connection, {"u-data"});
        broken.RunSync(&session);
        QVERIFY(broken.IsCompleted());
        QCOMPARE(broken.GetPools().size(), 0);
        QCOMPARE(broken.GetErrors().size(), 1);
        QVERIFY(problems(DrWizardType::Failover).endsWith("(unfixable)"));
        server.set("vbd", "OpaqueRef:vbd", {{"currently_attached", true}});
        server.set("vdi", "OpaqueRef:vdi-meta", {{"VBDs", QJsonArray{"OpaqueRef:vbd"}}});
        DrLoadMetadataAction own(&connection, {"u-data"});
        own.RunSync(&session);
        QCOMPARE(own.GetErrors().size() + own.GetPools().size(), 0);

        QCOMPARE(server.openDatabases, 0);
        QCOMPARE(server.complaints.join(", "), QString());
    }

    void workbookContainsTextAndNumbers()
    {
        XlsxWriter writer;
        writer.AddSheet({"a/b", {{"Name", "Count"}, {QString("=1+1 <&>") + QChar(1), "12"}, {"12", "-"}}, {1}});
        writer.AddSheet({"A:B", {{"x"}}, {}});
        const QByteArray book = writer.ToByteArray(); // not compressed, so the content can be seen
        QVERIFY(book.startsWith("PK\x03\x04"));
        QVERIFY(book.contains("<sheet name=\"a b\""));
        QVERIFY(book.contains("<sheet name=\"A B (2)\""));
        QVERIFY(book.contains("r=\"A2\" t=\"inlineStr\""));
        QVERIFY(book.contains(">=1+1 &lt;&amp;&gt;</t>"));
        QVERIFY(!book.contains("<f>"));
        QVERIFY(book.contains("<c r=\"B2\"><v>12</v></c>"));
        QVERIFY(book.contains("<c r=\"A3\" t=\"inlineStr\">")); // a name stays a name
        QVERIFY(book.contains("<c r=\"B3\" t=\"inlineStr\">"));
    }
};

QTEST_GUILESS_MAIN(XenLibTests)
#include "test_main.moc"
