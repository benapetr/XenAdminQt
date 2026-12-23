# Action porting status

What is left to port from the C# action framework (`xenadmin/XenModel/Actions/` and
`xenadmin/XenAdmin/Actions/`). How actions work and how to add one is described in
[docs/actions.md](../../../../docs/actions.md).

The framework and most of the C# actions are ported: VM lifecycle, snapshots, snapshot
schedules, vApps, vTPM, import and export, hosts, pools, HA, clustering, storage, disks,
networking, GPU, VM USB, Active Directory, NRPE, alerts, custom fields and performance
graphs. Ported means the code exists and is used, not that every path was tested against
a live server.

Some actions have no file of their own. Small related ones share a file (for example
`ad/adactions`, `vm/vmssactions`, `vm/vmapplianceactions`, `nrpe/nrpeactions`,
`pool/clusteringactions`), and one-off calls use `DelegatedAsyncOperation`.

## Framework gaps

- [ ] **Folders skip the role check.** Folder commands go through `FoldersManager` with the
  connection's own session. All other actions list the calls they need through
  `AddApiMethodToRoleCheck()`; `AsyncOperation` checks the list before `run()` and lets
  the user log in as someone else (`RoleElevationDialog`), as C# `AsyncAction` does. List
  only calls that the action makes, or users who are allowed to run it are asked too.
- [ ] **Audit logging.** `auditLogSuccess()`, `auditLogCancelled()` and `auditLogFailure()`
  write plain `qDebug()`/`qWarning()` lines with the action title only.

## Obsolete request path

These still build JSON-RPC by hand and send it with `XenConnection::SendRequest()`. They
should use static `XenAPI` bindings and the action's session:

- [ ] `commands/tag/renametagcommand.cpp`
- [ ] `commands/tag/deletetagcommand.cpp`

## C# actions not ported

| C# action | Needed for |
|-----------|------------|
| `DR/*` | Disaster recovery wizards; the menu is disabled |
| `HostBackupRestoreAction` | Server backup and restore; the menu items are disabled |
| `DockerContainerLifetimeAction`, `RunContainerPluginAction` | Container tab and controls; the toolbar handlers are placeholders |
| `SetUsbPassthroughAction` | Host USB tab |
| `SuspendAndShutdownVMsAction` | C#'s dialog for suspending VMs when a server is short of memory |
| `ExportResourceReportAction` | Pool > Export Resource Data; the menu item is disabled |
| `StatusReport/*`, `SingleHostStatusAction`, `GetSystemStatusCapabilities`, `DestroyHostCrashDumpAction` | Server status reports |

`SrScanAction` is ported but nothing uses it.

C#'s iSCSI and Fibre Channel probe actions are not separate classes here: the New SR wizard
uses `SrProbeAction` and `SR.probe_ext`. `VMsWhichCanBeMigratedAction` is left out because
C# does not use it either.

## Not planned

These depend on Citrix services or licensing that XCP-ng does not have:

- Licensing (`ApplyLicenseAction`, `ApplyLicenseEditionAction`)
- Workload Balancing (`WLB/*`), apart from the VM recommendation code already in `wlb/`
- Health Check, PVS (`PVS/*`) and Conversion Manager (`XCM/*`)

## Undecided

- Updates (`Updates/*`, `Pool_Patch/*`, `Pool_update/*`, `SupplementalPack/*`). C# is built
  around Citrix hotfixes and its CDN, so it is unclear what is useful for XCP-ng.
