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

#ifndef XENAPI_VM_H
#define XENAPI_VM_H

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include "xenlib_global.h"

namespace XenAPI
{
    class Session;

    /**
     * @brief XenAPI VM class - Static methods for VM operations
     *
     * Qt equivalent of C# XenAPI.VM class. All methods are static and mirror
     * the C# XenServer API bindings exactly.
     *
     * Matches: xenadmin/XenModel/XenAPI/VM.cs
     */
    class XENLIB_EXPORT VM
    {
        public:
            // VM lifecycle operations

            /**
             * @brief Create a new VM and return its reference.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param record A QVariantMap with the VM fields to set on creation
             * @return OpaqueRef of the new VM
             */
            static QString create(Session* session, const QVariantMap& record);

            /**
             * @brief Create a new VM asynchronously; returns a task ref.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param record A QVariantMap with the VM fields to set on creation
             * @return Task OpaqueRef
             */
            static QString async_create(Session* session, const QVariantMap& record);

            /**
             * @brief Start the specified VM. Only valid when VM is Halted.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param start_paused Instantiate VM in paused state if true
             * @param force Attempt to force the VM to start; if false the VM may fail pre-boot checks
             */
            static void start(Session* session, const QString& vm, bool start_paused, bool force);

            /**
             * @brief Start the specified VM asynchronously; returns a task ref.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param start_paused Instantiate VM in paused state if true
             * @param force Attempt to force the VM to start
             * @return Task ref for async operation
             */
            static QString async_start(Session* session, const QString& vm, bool start_paused, bool force);

            /**
             * @brief Start the specified VM on a particular host. Only valid when VM is Halted.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The Host on which to start the VM
             * @param start_paused Instantiate VM in paused state if true
             * @param force Attempt to force the VM to start
             */
            static void start_on(Session* session, const QString& vm, const QString& host, bool start_paused, bool force);

            /**
             * @brief Start the specified VM on a particular host asynchronously; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The Host on which to start the VM
             * @param start_paused Instantiate VM in paused state if true
             * @param force Attempt to force the VM to start
             * @return Task ref for async operation
             */
            static QString async_start_on(Session* session, const QString& vm, const QString& host, bool start_paused, bool force);

            /**
             * @brief Resume the specified VM. Only valid when VM is Suspended.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param start_paused Resume VM in paused state if true
             * @param force Attempt to force the VM to resume
             */
            static void resume(Session* session, const QString& vm, bool start_paused, bool force);

            /**
             * @brief Resume the specified VM asynchronously; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param start_paused Resume VM in paused state if true
             * @param force Attempt to force the VM to resume
             * @return Task ref for async operation
             */
            static QString async_resume(Session* session, const QString& vm, bool start_paused, bool force);

            /**
             * @brief Resume the specified VM on a particular host. Only valid when VM is Suspended.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The Host on which to resume the VM
             * @param start_paused Resume VM in paused state if true
             * @param force Attempt to force the VM to resume
             */
            static void resume_on(Session* session, const QString& vm, const QString& host, bool start_paused, bool force);

            /**
             * @brief Resume the specified VM on a particular host asynchronously; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The Host on which to resume the VM
             * @param start_paused Resume VM in paused state if true
             * @param force Attempt to force the VM to resume
             * @return Task ref for async operation
             */
            static QString async_resume_on(Session* session, const QString& vm, const QString& host, bool start_paused, bool force);

            /**
             * @brief Attempt a clean shutdown of a VM; fall back to hard shutdown on failure.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void clean_shutdown(Session* session, const QString& vm);

            /**
             * @brief Asynchronous clean shutdown; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_clean_shutdown(Session* session, const QString& vm);

            /**
             * @brief Perform a hard shutdown (stop without clean shutdown).
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void hard_shutdown(Session* session, const QString& vm);

            /**
             * @brief Asynchronous hard shutdown; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_hard_shutdown(Session* session, const QString& vm);

            /**
             * @brief Suspend the specified VM to disk. Only valid when VM is Running.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void suspend(Session* session, const QString& vm);

            /**
             * @brief Asynchronous suspend; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_suspend(Session* session, const QString& vm);

            /**
             * @brief Attempt a clean reboot of a VM; fall back to hard reboot on failure.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void clean_reboot(Session* session, const QString& vm);

            /**
             * @brief Asynchronous clean reboot; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_clean_reboot(Session* session, const QString& vm);

            /**
             * @brief Hard reboot the VM (immediate stop and restart).
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void hard_reboot(Session* session, const QString& vm);

            /**
             * @brief Asynchronous hard reboot; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_hard_reboot(Session* session, const QString& vm);

            /**
             * @brief Pause the specified VM. This can only be called when the specified VM is in the Running state.
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void pause(Session* session, const QString& vm);

            /**
             * @brief Asynchronous pause; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_pause(Session* session, const QString& vm);

            /**
             * @brief Resume the specified VM. This can only be called when the specified VM is in the Paused state.
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void unpause(Session* session, const QString& vm);

            /**
             * @brief Asynchronous unpause; returns a task ref.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_unpause(Session* session, const QString& vm);

            /**
             * @brief Assert whether a VM can boot on this host.
             * First published in XenServer 6.1.
             * @param session The session
             * @param self The opaque_ref of the given vm
             * @param host The host on which we want to assert the VM can boot
             */
            static void assert_can_boot_here(Session* session, const QString& self, const QString& host);

            /**
             * @brief Assert whether all SRs required to recover this VM are available.
             * First published in XenServer 5.0.
             * @param session The session
             * @param self The opaque_ref of the given vm
             * @param session_to The session to which we want to recover the VM.
             */
            static void assert_can_migrate(Session* session, const QString& self, const QString& session_to);
            static void assert_can_migrate(Session* session, const QString& self,
                                           const QVariantMap& dest, bool live,
                                           const QVariantMap& vdi_map, const QVariantMap& vif_map,
                                           const QVariantMap& options);

            /**
             * @brief Assert whether the VM is agile (i.e. can be migrated without downtime).
             * Used for HA protection checks.
             * First published in XenServer 5.0.
             * @param session The session
             * @param self The opaque_ref of the given vm
             */
            static void assert_agile(Session* session, const QString& self);

            /**
             * @brief Get the list of allowed VBD device numbers
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return List of allowed device numbers as QVariant (QStringList)
             */
            static QVariant get_allowed_VBD_devices(Session* session, const QString& vm);
            static QVariant get_allowed_VIF_devices(Session* session, const QString& vm);

            /**
             * @brief Get the full record for a VM
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return VM record as QVariantMap
             */
            static QVariantMap get_record(Session* session, const QString& vm);

            /**
             * @brief Get all VMs and their records
             * First published in XenServer 4.0.
             * @param session The session
             * @return Map of VM refs to VM records
             */
            static QVariantMap get_all_records(Session* session);

            /**
             * @brief Query a performance data source for a VM
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param data_source The data source name
             * @return Data source value
             *
             * Matches C# VM.query_data_source()
             */
            static double query_data_source(Session* session, const QString& vm, const QString& data_source);

            /**
             * @brief Get available data sources for a VM
             * @param session Active Xen session
             * @param vm VM opaque reference
             * @return List of data source records
             *
             * Matches C# VM.get_data_sources()
             */
            static QList<QVariantMap> get_data_sources(Session* session, const QString& vm);

            /**
             * @brief Enable recording of a VM data source
             * @param session Active Xen session
             * @param vm VM opaque reference
             * @param data_source Data source name
             *
             * Matches C# VM.record_data_source()
             */
            static void record_data_source(Session* session, const QString& vm, const QString& data_source);

            /**
             * @brief Forget archived records for a VM data source
             * @param session Active Xen session
             * @param vm VM opaque reference
             * @param data_source Data source name
             *
             * Matches C# VM.forget_data_source_archives()
             */
            static void forget_data_source_archives(Session* session, const QString& vm, const QString& data_source);

            /**
             * @brief Set the suspend VDI for a suspended VM
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value The new value for suspend_VDI
             */
            static void set_suspend_VDI(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Migrate a VM to another Host (async)
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The target host
             * @param options Extra configuration operations (live migration, etc.)
             * @return Task ref for async operation
             */
            static QString async_pool_migrate(Session* session, const QString& vm, const QString& host, const QVariantMap& options);

            /**
             * @brief Clone a VM (async)
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param new_name The name of the cloned VM
             * @return Task ref for async operation
             */
            static QString async_clone(Session* session, const QString& vm, const QString& new_name);

            /**
             * @brief Clone a VM (sync)
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param new_name The name of the cloned VM
             * @return VM ref of the cloned VM
             */
            static QString clone(Session* session, const QString& vm, const QString& new_name);

            /**
             * @brief Copy a VM to an SR (async)
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param new_name The name of the copied VM
             * @param sr The SR to copy the VM to
             * @return Task ref for async operation
             */
            static QString async_copy(Session* session, const QString& vm, const QString& new_name, const QString& sr);

            /**
             * @brief Provision a VM (async)
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Task ref for async operation
             */
            static QString async_provision(Session* session, const QString& vm);

            /**
             * @brief Destroy a VM
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             */
            static void destroy(Session* session, const QString& vm);

            /**
             * @brief Set the is_a_template field
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for is_a_template
             */
            static void set_is_a_template(Session* session, const QString& vm, bool value);

            /**
             * @brief Set the name_label field
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for name_label
             */
            static void set_name_label(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Set the name_description field
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for name_description
             */
            static void set_name_description(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Set the tags field
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for tags
             */
            static void set_tags(Session* session, const QString& vm, const QStringList& value);

            /**
             * @brief Set the suspend_SR field
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for suspend_SR (opaque_ref)
             */
            static void set_suspend_SR(Session* session, const QString& vm, const QString& value);

            // Snapshot operations

            /**
             * @brief Snapshot the specified VM asynchronously, creating a new VM record.
             *
             * Snapshot exploits SR capabilities (e.g., Copy-on-Write).
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param new_name The name of the snapshotted VM
             * @return Task ref for async operation (ref of the newly created VM)
             */
            static QString async_snapshot(Session* session, const QString& vm, const QString& new_name);

            // VM.snapshot_with_quiesce is deliberately not bound: xapi removed it in XenServer 7.6
            // (Quebec) and it always fails with VM_SNAPSHOT_WITH_QUIESCE_NOT_SUPPORTED.
            /**
             * @brief Checkpoint the specified VM asynchronously (includes memory image).
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param new_name The name of the checkpointed VM
             * @return Task ref for async operation (ref of the newly created VM)
             */
            static QString async_checkpoint(Session* session, const QString& vm, const QString& new_name);

            /**
             * @brief Revert the specified VM to a previous snapshot asynchronously.
             * @param session The session
             * @param snapshot The opaque_ref of the snapshot
             * @return Task ref for async operation
             */
            static QString async_revert(Session* session, const QString& snapshot);

            // Memory configuration

            /**
             * @brief Set the memory limits of the VM.
             *
             * First published in XenServer 4.0.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param static_min New value for memory_static_min (bytes)
             * @param static_max New value for memory_static_max (bytes)
             * @param dynamic_min New value for memory_dynamic_min (bytes)
             * @param dynamic_max New value for memory_dynamic_max (bytes)
             */
            static void set_memory_limits(Session* session, const QString& vm,
                                          qint64 static_min, qint64 static_max,
                                          qint64 dynamic_min, qint64 dynamic_max);

            /**
             * @brief Set the dynamic memory range (for running VMs).
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param dynamic_min New value for memory_dynamic_min (bytes)
             * @param dynamic_max New value for memory_dynamic_max (bytes)
             */
            static void set_memory_dynamic_range(Session* session, const QString& vm,
                                                 qint64 dynamic_min, qint64 dynamic_max);

            /**
             * @brief Set control domain memory target for VM.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param memory New target memory (bytes)
             *
             * Matches C# VM.set_memory()
             */
            static void set_memory(Session* session, const QString& vm, qint64 memory);

            // VCPU configuration

            /**
             * @brief Set the maximum number of VCPUs for a halted VM.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for VCPUs_max
             */
            static void set_VCPUs_max(Session* session, const QString& vm, qint64 value);

            /**
             * @brief Set the number of VCPUs at startup for a halted VM.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value New value for VCPUs_at_startup
             */
            static void set_VCPUs_at_startup(Session* session, const QString& vm, qint64 value);

            /**
             * @brief Set the number of VCPUs for a running VM (hotplug).
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param nvcpu The number of VCPUs
             */
            static void set_VCPUs_number_live(Session* session, const QString& vm, qint64 nvcpu);

            /**
             * @brief Migrate VM asynchronously (cross-pool)
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param dest Destination host/session data from Host.migrate_receive
             * @param live Live migration flag
             * @param vdi_map VDI to SR mapping
             * @param vif_map VIF to Network mapping
             * @param options Migration options (e.g., {"copy": "true"} for copy operation)
             * @return Task reference
             */
            static QString async_migrate_send(Session* session, const QString& vm,
                                              const QVariantMap& dest, bool live,
                                              const QVariantMap& vdi_map, const QVariantMap& vif_map,
                                              const QVariantMap& options);

            /**
             * @brief Set HA restart priority for VM
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Priority: "" (empty = do not restart), "restart", "best-effort"
             *
             * Sets the VM's restart priority when using HA. Common values:
             * - "" (empty) = Do not restart automatically
             * - "restart" = Always restart
             * - "best-effort" = Restart if possible
             */
            static void set_ha_restart_priority(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Set VM start order for HA
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Start order (0-n, lower starts first)
             *
             * Sets the order in which VMs are started during HA recovery.
             * VMs with lower order values start first.
             */
            static void set_order(Session* session, const QString& vm, qint64 value);

            /**
             * @brief Set VM start delay for HA
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Delay in seconds before starting next VM
             *
             * Sets the delay between starting this VM and the next VM in the HA sequence.
             */
            static void set_start_delay(Session* session, const QString& vm, qint64 value);

            //! VM.call_plugin: calls a function of a guest plugin (e.g. guest-agent-operation)
            static QString call_plugin(Session* session, const QString& vm, const QString& plugin,
                                       const QString& function, const QVariantMap& args);

            //! VM.set_snapshot_schedule; an empty ref takes the VM out of its schedule
            static void set_snapshot_schedule(Session* session, const QString& vm, const QString& vmss);

            //! VM.set_appliance; an empty ref removes the VM from its vApp
            static void set_appliance(Session* session, const QString& vm, const QString& appliance);

            /**
             * @brief Set HVM shadow memory multiplier (offline)
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Shadow multiplier value
             */
            static void set_HVM_shadow_multiplier(Session* session, const QString& vm, double value);

            /**
             * @brief Set shadow memory multiplier on a running VM
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Shadow multiplier value
             */
            static void set_shadow_multiplier_live(Session* session, const QString& vm, double value);

            /**
             * @brief Set HVM boot policy (e.g., "BIOS order")
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param value Boot policy string (e.g., "BIOS order", "")
             *
             * First published in XenServer 4.0.
             * Deprecated in XenServer 7.5.
             */
            static void set_HVM_boot_policy(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Set HVM boot parameters (e.g., boot order)
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @param bootParams Map of boot parameters (e.g., {"order": "DN"} for DVD then Network)
             *
             * Boot order examples:
             * - "C" = hard disk
             * - "D" = DVD/CD-ROM
             * - "N" = network PXE boot
             * - "DN" = DVD first, then network
             *
             * First published in XenServer 4.0.
             */
            static void set_HVM_boot_params(Session* session, const QString& vm, const QVariantMap& bootParams);

            /**
             * @brief Get HVM boot policy
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @return Boot policy string
             */
            static QString get_HVM_boot_policy(Session* session, const QString& vm);

            /**
             * @brief Get HVM boot parameters
             * @param session Active XenSession
             * @param vm VM opaque reference
             * @return Map of boot parameters
             */
            static QVariantMap get_HVM_boot_params(Session* session, const QString& vm);

            /**
             * @brief Get the power state of the VM
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Power state string (e.g., "Running", "Halted", etc.)
             *
             * Matches C# VM.get_power_state()
             */
            static QString get_power_state(Session* session, const QString& vm);
            /**
             * @brief Set PV args
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param value The PV args string
             *
             * Matches C# VM.set_PV_args()
             */
            static void set_PV_args(Session* session, const QString& vm, const QString& value);
            static void set_PV_bootloader(Session* session, const QString& vm, const QString& value);

            /**
             * @brief Set other_config
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param otherConfig Map of other_config values
             *
             * Matches C# VM.set_other_config()
             */
            static void set_other_config(Session* session, const QString& vm, const QVariantMap& otherConfig);

            /**
             * @brief Add a key/value pair to other_config
             *
             * Matches C# VM.add_to_other_config()
             */
            static void add_to_other_config(Session* session, const QString& vm, const QString& key, const QString& value);

            /**
             * @brief Remove a key from other_config (no error if absent)
             *
             * Matches C# VM.remove_from_other_config()
             */
            static void remove_from_other_config(Session* session, const QString& vm, const QString& key);

            /**
             * @brief Set VCPUs_params
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param vcpusParams Map of VCPUs_params values
             *
             * Matches C# VM.set_VCPUs_params()
             */
            static void set_VCPUs_params(Session* session, const QString& vm, const QVariantMap& vcpusParams);

            /**
             * @brief Set platform
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param platform Platform map
             *
             * Matches C# VM.set_platform()
             */
            static void set_platform(Session* session, const QString& vm, const QVariantMap& platform);

            /**
             * @brief Set affinity
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param host The host ref or XENOBJECT_NULL
             *
             * Matches C# VM.set_affinity()
             */
            static void set_affinity(Session* session, const QString& vm, const QString& host);

            //! Copy the BIOS strings of a host to a VM that was never started
            static void copy_bios_strings(Session* session, const QString& vm, const QString& host);

            /**
             * @brief Create a new blob associated with this VM.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @param name The name/label for the blob
             * @param mimeType MIME type of the blob
             * @param isPublic Whether the blob should be public
             * @return The opaque_ref of the created blob
             */
            static QString create_new_blob(Session* session, const QString& vm, const QString& name, const QString& mimeType, bool isPublic);

            /**
             * @brief Retrieve WLB (Workload Balancing) recommendations for VM placement.
             *
             * Returns a map of host refs to recommendation arrays. Each recommendation is a string array:
             * - ["WLB", "star_rating"] - Success with star rating (0.0-5.0)
             * - ["WLB", "0.0", "reason"] - Zero rating with reason
             * - [error_code, detail, detail] - XenAPI error
             *
             * First published in XenServer 5.5.
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return Map of host opaque_ref -> recommendation string array
             *
             * Matches C# VM.retrieve_wlb_recommendations()
             */
            static QHash<QString, QStringList> retrieve_wlb_recommendations(Session* session, const QString& vm);

            /**
             * @brief Get the list of VIF refs attached to this VM
             * @param session The session
             * @param vm The opaque_ref of the given VM
             * @return List of VIF opaque_refs
             *
             * Matches C# VM.get_VIFs()
             */
            static QStringList get_VIFs(Session* session, const QString& vm);

            //! VM.get_possible_hosts: hosts the VM could run on
            static QStringList get_possible_hosts(Session* session, const QString& vm);

            static QString get_by_uuid(Session* session, const QString& uuid);

            //! Marks the VM as halted without touching anything else, so the image of a suspended VM is kept
            static void power_state_reset(Session* session, const QString& vm);

        private:
            VM() = delete; // Static class, no instances
            ~VM() = delete;
    };
} // namespace XenAPI

#endif // XENAPI_VM_H
