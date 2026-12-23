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

- [ ] **Role checks before running.** Actions list the calls they need through
  `AddApiMethodToRoleCheck()`, but nothing reads the list. `AsyncOperation` should check it
  before `run()`, as C# `AsyncAction` does. `Role::SessionCanPerform()` already does the
  check for a single call and is used by consoles and alerts.
- [ ] **Role elevation.** There is no equivalent of C#'s prompt for another user's
  credentials, or of running an action with an elevated session.
- [ ] **Audit logging.** `auditLogSuccess()`, `auditLogCancelled()` and `auditLogFailure()`
  write plain `qDebug()`/`qWarning()` lines with the action title only.
- [ ] **Exit warning.** `MainWindow` warns about running operations only when their title
  contains "import", so exports, also marked unsafe to exit, are interrupted silently.

## API calls to move off the UI thread

These use the connection's own session and block the UI while they wait:

- [ ] `settingspanels/hostpoweroneditpage.cpp`: reads the power-on password secret while the
  page loads.
- [ ] `tabpages/snapshotstabpage.cpp`: `showDetailsForSnapshot()` downloads the screenshot.
- [ ] `dialogs/crosspoolmigratewizard.cpp`: `canMigrateVmToHost()` runs for every VM and host
  while the destination lists are filled.

## Obsolete request path

These still build JSON-RPC by hand and send it with `XenConnection::SendRequest()`. They
should use static `XenAPI` bindings and the action's session:

- [ ] `commands/tag/renametagcommand.cpp`
- [ ] `commands/tag/deletetagcommand.cpp`
- [ ] `settingspanels/hostpoweroneditpage.cpp` (`secret.get_value`)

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
