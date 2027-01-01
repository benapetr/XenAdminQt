# Changelog

Notable user-visible changes to XenAdminQt are documented here. The project is
still beta software; entries focus on features, behavior changes, bug fixes,
and supported build or packaging targets. Pure refactoring and routine cleanup
are omitted.

## [Unreleased]

### Added

- The Storage tab of servers and pools and the storage lists in dialogs show a bar
  with how full each storage repository is, in front of the numbers.
- Disaster recovery can be configured: Pool > Disaster Recovery > Configure...
  selects the storage repositories on which a pool keeps a copy of its VM
  configuration, so that its VMs can be recovered in another pool.
- Added the Disaster Recovery wizard, which recovers the vApps and VMs of another
  pool from its mirrored storage: failover, failback, and a test failover that
  removes what it recovered at the end. It finds storage repositories on
  iSCSI targets and Fibre Channel adapters, and checks before it starts what
  would prevent the recovery. This has not been tried on real servers yet.

### Fixed

- The panel for editing a search was white on white in dark mode.
- Consoles could stay black after opening until a key was pressed or the mouse was clicked.
- The Choose Columns button of the Search tab was hardly visible and did nothing.
  It is now next to Export... and shows and hides columns. All buttons with a
  menu have their normal size on macOS.
- Fixed steadily increasing memory use during background tree refreshes by
  releasing temporary navigation and search-tree helpers. The debug window now
  has a configurable history limit in Logging options, defaulting to the latest
  10,000 lines instead of retaining the entire session log.
- VM memory bars now show the original min/max arrow markers and use the same
  ballooning-support check as the memory controls.
- Completed host Memory tab group headers with VM names and icons, Show all/Hide,
  preserved expansion and scroll position, single/group memory editing, and the
  control-domain memory link. Group edits use shared host capacity and the most
  restrictive selected VM limits, with confirmation before required restarts.
- Exiting now warns about every unfinished task, as in XenCenter, not only
  imports; quitting during an export used to interrupt it without asking. Exports
  and imports are cancelled cleanly if you exit anyway, and the warning closes by
  itself when the last task finishes instead of staying open with an empty list.
- An SR's Virtual Disks tab no longer lists internal "base copy" disks, missing
  disks, or hidden disks unless View > Show Hidden Objects is on, as in XenCenter.
- The window no longer freezes while waiting for the server in three places: the
  server properties Power On page, snapshot screenshots, and the destination
  lists of the cross-pool migration wizard. The wizard shows destinations as
  "waiting..." until they are checked, as in XenCenter.
- Finished tasks now close their server connection. Each one used to stay open
  until the program exited, so a long session collected connections and threads.
- Fixed random crashes when a task finished or was cancelled, or when the window
  that started it was closed while it was still running, and a crash when
  creating a DVD drive for a VM.
- The events list, and the warning about unfinished tasks on exit, no longer miss
  some tasks at random.
- The events list now leaves out the same minor tasks as XenCenter. Saving a
  properties window adds one "Update Properties" entry instead of one more for
  many of the changes in it, and storage probes and other helper tasks are no
  longer listed. Removing a VM's HA protection to start it, and changing VM
  autostart, are listed now.
- The events list keeps the last 1000 tasks, as in XenCenter, instead of growing
  until the program exits. Unfinished tasks are not dropped.
- The events page now opens at once; with a few hundred tasks in it the window
  used to freeze for many seconds, and briefly for every new task. Tasks that
  started while the page was open now get their own Actions button, and long
  messages are no longer cut off after the window is resized.
- Changing an internal network to an external one in its properties now converts
  that network. It used to create a second network with the same name.
- Expanded tasks on the events page stay expanded when other tasks are added or
  removed, and with the list sorted by status or message, a running task no
  longer shows its text on another task's row.
- Failed and cancelled tasks can now be dismissed from the events page, as in
  XenCenter; only successful ones could, so the red error count never went away.
  Tasks that finish while the page is open can be dismissed right away.
- The events page now shows the server of finished tasks; the Location column
  was empty for them after the page was reopened, and the location filter did not
  hide them.
- A group of tasks run at the same time, such as creating several SRs, no longer
  hangs forever when one of them fails, and now reports the error. Reclaiming
  space on several SRs, repairing several SRs, and deleting folders failed at once
  and work now.
- Tasks that your role does not allow no longer start and fail halfway. You are
  told which roles may run them, and can log in as another user for that one task
- Exporting to OVF/OVA and importing an XVA file no longer require a more
  powerful role than the server does
- Requests are sent to the server at once instead of after up to 0.1 seconds, so
  tasks that make many calls finish sooner
- Changing folders and tags, the log destination, and joining a pool now also
  check your role first. Servers you may not add to a pool say so in the menu
- Renaming or deleting a folder in the Change Folder dialog now changes it on the
  server; objects used to return to the old folder. Folders are renamed and
  deleted on every connected server that has them, and deleting a folder also
  deletes empty folders inside it
- The wizards for migrating and copying VMs, HA, import and export now show the
  same permission check as XenCenter for users who log in with a role. It says
  what the role does not allow in plain words, checks both pools of a migration,
  and stops there or turns off only the part that is not allowed. The migration
  wizard used to let you go on by ticking a box
- The wizards for a new VM, SR, snapshot schedule and vApp check your permissions
  first, as in XenCenter. A role that may create VMs but not choose the home
  server, memory or virtual GPU gets the template's settings for these; creating
  a VM used to fail halfway for it
- Copying a VM or template, rotating the pool secret, installing or resetting a
  server certificate, and changing HA settings tell you at once if your role does
  not allow it, before you fill in a dialog. Deleting folders and tags is refused
  if you only have read-only access to a server they are on, as in XenCenter
- When the server refuses something because of your role, the error names your
  role and the roles that may do it, as in XenCenter, not the internal name of
  the server call
- The title bar shows who is logged in to the selected server and with what role.
  In the notifications, Dismiss is turned off for alerts your role does not let
  you dismiss, and its tooltip says why
- Saved passwords are encrypted with AES, using a key in a file of its own next to
  the settings. They used to be only scrambled, with the key in the settings file.
  Both files can now be read only by your user account. Passwords saved before are
  converted, but older versions can't read them any more. Builds without crypto
  support no longer save passwords
- When a task on the server fails or is cancelled, the operation that waits for it
  stops there, as in XenCenter. Most used to go on with the next step and only
  report the error at the end: a server was switched off although one of its VMs
  could not be shut down, and a pool forgot a server's storage although the server
  could not be removed
- Answering No when a server can only be shut down or enter maintenance mode if HA
  tolerates fewer failures now cancels that. It used to go on regardless. The
  question names the server and says if HA would no longer be guaranteed, as in
  XenCenter, and can't crash the program any more
- If a server can't be shut down, the error appears in the events list like any
  other, and the server is enabled again, as in XenCenter
- Entering maintenance mode opens the same window as in XenCenter: it lists the VMs
  on the server, says which of them can't be migrated and why, and offers to eject
  the CD, suspend, or shut down each one. If the server is the pool's coordinator,
  you choose the new one. Recommendations of Workload Balancing are not included
- Exiting maintenance mode offers to bring back the VMs that were on the server,
  also if it entered maintenance mode with XenCenter
- A server that is marked as being in maintenance mode but is enabled, for example
  after a restart, is disabled again when you connect, as in XenCenter
- Servers with USB devices now have the USB tab, as in XenCenter. It lists the
  devices and the VMs that use them, and allows passing a device through to VMs.
  Before, that had to be allowed with another program before a device could be
  attached in the VM's properties
- TLS certificate verification can now be turned on for a pool, from the Pool
  menu, from the General tab, or when connecting to a pool that doesn't have it.
  The General tab names the servers on which it is off although the pool has it
- The resources of a pool can now be exported to an Excel (.xlsx) or CSV file from
  the Pool menu: its servers, networks, storage, virtual disks, VMs and GPUs, with
  the current load of all servers in the pool
- Servers can now be backed up to a file, and such a file be loaded to a server,
  from the Server menu. A backup only gets its name once the server says that it
  is complete
- The debug log no longer contains the session ID of file transfers
- Uploads to the server are no longer reported as failed after they succeeded.
  This happened when the server confirmed the request before the whole file was
  sent, which it always does: restoring a server showed an error, and importing
  a disk image or OVF package deleted the disk it had just uploaded
- Uploads through an HTTP proxy no longer break off when the server pauses, or
  end early when the connection is slow
- Moving a virtual disk to another storage no longer leaves the VM without the
  disk. The original is only deleted once the copy is attached everywhere, and
  an error says where that failed
- An OVF or OVA export no longer reports success with an incomplete disk when the
  server fails or the connection is lost, and a failed export leaves the disks of
  an earlier one alone
- The button for the SSH console only uses real IP addresses. A VM could report
  a made-up one that ran commands on the computer of the user (Linux)
- Cancelling the prompt for the main password at startup no longer erases the
  saved servers and passwords. The servers are listed without their passwords,
  which are there again after the next start with the main password
- Removing servers from a pool now warns that everything on their local storage
  is deleted, and "No" is the default answer
- The new storage wizard now finds an existing GFS2 SR on a LUN and offers to
  reattach it. It used to say that the LUN is empty and offered to format it.
  LUNs of different types selected together keep their own type
- The new storage wizard no longer offers to format a LUN if it couldn't find out
  what is on it, because the second check of the LUN failed or was cancelled
- Choosing to reattach the SR found on an iSCSI LUN no longer creates a new SR,
  which would have erased the LUN
- Software iSCSI storage can be created and attached again. Scanning a target
  always failed. The IQNs and LUNs are now listed as in XenCenter, none of several
  is selected by itself, and changing the target clears what was found on the old
- The new storage wizard works on a standalone server. Finish used to say that
  the pool information is missing if the pool has no name
- Disks made with a new VM or added to one are marked as belonging to it, as in
  XenCenter, and so are unused disks that are attached. Moving a VM used to leave
  such disks behind and still report success
- Deleting a VM only preselects the disks that belong to it. Every disk that no
  other VM uses was preselected, also one that was only attached to the VM
- Changing the boot options of a VM, the VM auto-start of a server or the
  migration network of a pool no longer undoes other changes made at the same
  time, e.g. to custom fields or folders
- Saving performance alerts no longer undoes other changes made at the same time,
  e.g. to custom fields or folders
- The network of a physical NIC can no longer be removed on the Networking tab,
  which made every server forget that NIC. Networks that are part of a bond or
  still being created can't be edited or removed there either
- The Storage tab of a VM no longer deletes disks that other VMs use too, nor the
  system disk of a running VM
- Alerts from a server show their real date instead of 1 January 1970
- The toolbar of the Alerts page works: the filters by severity, server and date,
  Refresh, Export All (as CSV), Dismiss All and the new Dismiss Selected. None of
  the buttons did anything
- Dismissing alerts no longer crashes if one of them is deleted on the server while
  the question is open
- Importing from a URL or from a compressed .gz file no longer fails at once with
  "Unable to acquire XenAPI session"
- Importing from a URL no longer risks a damaged file or a frozen window, and a full disk is
  reported instead of leaving a truncated file
- A failed automatic reconnect no longer leaves a server "connecting" for ever, and after
  losing the pool coordinator the other pool members are tried for up to six minutes
- Taking time over a certificate question no longer fails the connection or blocks all
  later certificate questions, and the connection timeout option now also works above 10
  seconds
- Removing a server right after cancelling its connection attempt can no longer crash the
  application
- A server whose event connection can't be opened is reconnected instead of staying
  connected without any updates, and disconnecting right after connecting no longer
  crashes
- Operations that keep the server busy for more than a minute, like creating a large SR,
  are no longer reported as failed while the server still works on them
- The alerts of a server disappear when it is disconnected or removed; opening the Alerts
  page after removing a server could crash
- The Alerts page and the alert count include the messages that were already on a server
  when connecting, not only new ones
- Windows that show a server, such as the export wizard or the scheduled snapshots, close
  when the server is disconnected or removed instead of crashing later
- Connecting to a big pool and many changes at once no longer keep the program busy with
  rebuilding the folders after every single object
- Importing an OVF/OVA package or a disk image reports an error, and removes what it has
  created, if a disk, a network interface or a vTPM can't be created; a failed or
  cancelled upload no longer leaves its disk on the server
- Importing an OVF/OVA package or a disk image no longer fails when the VM is created, and
  a disk image imported with UEFI becomes a VM that can boot
- Moving a VM to another storage works, and if the copy of a disk can't be attached, the
  VM keeps the original and the copy is removed
- OVF export and OVF/VHD import work for storage that only another server of the pool can
  reach, such as its local storage
- Importing or exporting a VM shows an error instead of running for ever if the server
  refuses the transfer or can't be reached for it
- Imported OVF/OVA disks and disk images get the size of the disk instead of the size of
  the file, which made the upload fail
- The memory of VMs in OVF packages of XenCenter and VMware is no longer read as a few
  kilobytes, and disk sizes without a unit are bytes
- OVA packages with disk files of 8 GiB and more are written and read correctly, and a
  damaged package or a full disk is reported
- VMs that are exported together as an appliance keep their own disks when imported again
- Appliances exported with compressed disks can be imported, by other programs too, and a
  damaged or incomplete .gz file or a full disk is reported when decompressing
- VHD files can be imported again: they were taken for XVA files, as were VMDK files
- Imported appliances keep their network interfaces when the MAC address is left empty,
  and an incomplete MAC address is pointed out
- The storage chosen for a single disk of an imported appliance is used
- VMs with the same name in one OVF/OVA package are no longer mixed up when imported
- Each VM of an imported OVF/OVA package gets its own network cards and disks, with their
  MAC addresses, instead of a card for every network in the package
- The import wizard selects a network by default: the one with the same name as in the
  package, or else the first
- Secondary network interfaces of a server can be renamed, and changing their IP settings
  no longer fails because they already have a name
- The Configure button of the Networking tab works without selecting an interface first,
  and is disabled while HA is on, when IP addresses can't be changed
- The subnet mask, gateway, DNS servers and DHCP or static mode entered for a network
  interface are no longer lost, and settings that the server refused aren't shown as if
  they were in use
- Moving the management interface to another network in Configure IP Addresses no longer
  crashes, and it can swap networks with a secondary interface without losing the
  connection to the server before management has moved
- Changing the IP address, subnet mask, gateway or mode of the management interface asks
  for confirmation first, as the connection to the server may be lost
- Static IP settings of a pool are given out starting with the coordinator, then in
  natural order of the server names, so saving a change no longer moves the coordinator
  and the other servers to different addresses
- If the server refuses to move the management interface of a pool, or the move is
  cancelled, it is no longer moved server by server instead, which could cut servers off
- Configure IP Addresses of a pool leaves the addresses of the servers alone unless
  "Modify IP settings of all servers" is checked, so the DNS servers can be changed
  without giving the servers new addresses
- Configure IP Addresses of a pool no longer accepts an address range that runs past .255,
  which the servers refused after others may have been changed already
- Pressing OK in Configure IP Addresses no longer removes the IP address of an interface
  that the dialog didn't show, because its network is hidden
- NICs that both have a name as secondary interfaces can be bonded
- A network interface added to a VM is proposed as the first free device, it used to be
  always device 1, which the server refused if the VM had one
- Deleting a bond on the NICs tab warns if the bond carries the management or a secondary
  interface, and isn't allowed for the management interface while HA is on. An error while
  deleting a bond on the Networking tab is shown
- Memory editors now allow an independent static maximum for dynamic memory
  ranges, preserving existing maximum limits during dynamic-only edits.
- Deleting a disk that belongs to a VM snapshot destroyed only that disk and left a
  damaged snapshot behind. The whole snapshot is now deleted, and the question says so.
  Snapshot disks are also recognised when the disk they were taken from no longer exists
- A detached Hardware HBA or FCoE storage could not be attached again, and the wizard
  offered to format the selected disks instead. It now accepts only the disk that contains
  that storage and never offers to format one
- Attaching an existing disk to a VM and creating a DVD drive sent an incomplete request,
  which the server refuses
- Creating a VM with fewer vCPUs than its template has failed
- If the server refused to create a DVD drive, the action was still reported as successful
- Local storage was created as shared storage, so in a pool every server was asked to
  attach a disk that only one of them has. The summary of the New Storage wizard now also
  names the server on which it is created
- The New Storage wizard attached an existing NFS or SMB storage without a word, even if
  another pool used it. It now asks first, names the other pool if it is connected, and
  refuses storage that is attached already
- The server on which local storage is created can be chosen in the New Storage wizard, it
  used to be always the pool coordinator
- The local storage page of the New Storage wizard no longer has a "Browse" button and an
  "Available Space" line. They showed the files and the free space of the user's computer,
  not of the server
- Choosing a boot mode for a new VM undid network boot and the number of cores per socket
- The "Assign vTPM" option for a new VM did nothing
- Power-on settings of a server were not saved: Wake-on-LAN and "Disabled" were reported
  as successful without being sent, all others failed
- Cancelling an operation showed "Cancelled" at once, while the operation carried on: a VM
  was still deleted, a new VM was still created and started, and the remaining VMs were
  still started. An operation now stops at its next step, and is only shown as cancelled
  once it has stopped
- Cancelling the creation of a pool neither stopped the server that was joining nor kept
  the remaining servers from joining
- Creating a pool did not put the servers into the coordinator's Active Directory domain,
  although the dialog said so, and they could then not join
- XenAdmin could crash when it was closed, because threads of ended connections were still
  running. They also kept waiting for events for up to half a minute after disconnecting
- Disconnecting from a server warned about running tasks and waited for 6 seconds if any
  operation on it had failed or was cancelled before. After adding several servers to a
  pool at once, their own connections stayed in the list
- Answering No to the question of Restart Toolstack left operations in progress that never
  ended, and disconnecting from the server warned about them
- Changes in a properties dialog were lost if another tab was selected before pressing OK:
  alert thresholds, the HA restart priority, the bond mode, the iSCSI IQN of a server, the
  disk priority and the language of alert mails
- If an operation with a progress dialog failed, the dialog disappeared without a message
  in many places, for example when the server refused changes made in a properties dialog.
  It now stays open and shows the error
- Pressing Esc closed the progress dialog although the operation was still running, so the
  import wizard could go on with an incomplete file and storage could be created twice.
  Esc now cancels the operation if that is possible, and the dialog stays open until the
  operation has ended
- The summary of the New Storage wizard didn't show the provisioning that was chosen for
  iSCSI and HBA storage
- When looking for existing storage on an iSCSI or Fibre Channel LUN failed, the New
  Storage wizard showed the error twice
- Editing a VM's network interface dropped its locking mode, allowed IP addresses and
  other_config, so a locked interface was no longer protected against address spoofing
- Power On was never available for a server that had been shut down
- Editing a network interface of a running VM didn't say when the change needs a restart
  of the VM
- Ticking a server in the New Pool dialog froze the application
- The application could crash when search results were refreshed or opened after their
  server was disconnected or the object was deleted
- Events of virtual machines that were deleted since didn't say which VM they were about.
  They now show its name, and the details of an event show the UUID if the object is gone
- The Search tab of a server or pool was always empty. It now shows the pool or standalone
  server of the selected object, also if that is a VM, storage or a network
- The application could crash after a group of a saved search with two levels of groups
  was selected
- A search no longer shows an empty list while its condition is still "Select a
  filter...", and conditions on related objects no longer treat a missing object as
  undecided
- Pool > Add Server > "Connect and Add to Pool..." now adds the server to the pool; it
  only connected it
- The Organization and Saved Searches buttons open their menu wherever they are clicked,
  as in XenCenter; only the small arrow did, and the rest of the button just selected it
  without changing the tree
- Connecting asks for another password only when the user name or password is wrong. Other
  reasons, such as a user without a role or a server that is still booting, are shown
  instead, and a wrong password is no longer sent three times when nobody can be asked
- A user name corrected in the prompt after a failed login is now used; the app kept
  trying the old user name with the new password
- Connect All now asks for a missing or wrong password, one server at a time, as in
  XenCenter, instead of only reporting that the user name and password don't match.
- The Move and Cancel buttons of the Move VM window work; clicking them did nothing.
- Copying or moving a VM no longer blocks the whole program until it is finished. The
  window closes at once and the task goes on in the background, with its progress and any
  error in the events list. Clicking the button again while it stayed open used to start
  another copy.
- The number of server failures to tolerate can be changed in the HA window of a pool that
  already has HA; it used to jump back to the old value. OK is disabled while the number
  is higher than the pool can tolerate, as in XenCenter.
- Refusing a server's certificate ends the connection attempt at once. The same question
  used to come up three times, followed by a message that the connection failed.
- An open VM console no longer disconnects and reconnects each time the server refreshes
  the VM. It reconnects only when the VM really has another console, for example after a
  reboot.
- Full screen consoles no longer trap the mouse and keyboard: the bar at the top with the
  exit button can be used, and the main window reacts to the mouse again afterwards.
- Shortcuts of the main window no longer fire while you type in a VM console. Ctrl+Q
  (Cmd+Q on macOS) and the like go to the VM instead of quitting the program.
- The keyboard shortcuts of the VM console work: full screen, undocking and releasing the
  keyboard and mouse, with the keys chosen in the options. If the VM needs these keys
  itself, tick the new "Send all keys to VM" box below the console.
- After selecting a server or VM whose console can't be shown, because of missing
  permissions or a lost connection, the console of the previous VM no longer stays on the
  page and takes your keystrokes. An undocked console keeps running when you select
  another VM.
- Fixed a crash after disconnecting or forgetting a server while one of its consoles was
  undocked. The undocked window is now closed together with the connection.
- A VM console takes the keyboard when you open its tab, dock or undock it, change the
  scaling or send Ctrl+Alt+Del, without another click into it. While you move through the
  tree the keyboard stays there.
- The HA wizard no longer lets you continue with more host failures to tolerate than the
  pool can handle. The number it suggests is calculated after checking which VMs can be
  restarted on other servers, and Next waits for that check.
- Fixed crashes when a server is removed from the list after you viewed one of its VMs or
  while its pool is selected.
- Fixed a crash when the properties of a disk are closed while the program still looks up
  its possible positions. The lookup no longer opens a separate window.
- Saving the properties of a disk before its possible positions are known no longer
  unplugs the disk from a running VM. This also happened when only the name was changed.
- The tabs of the selected object no longer disappear when another server disconnects or
  can't be reached.
- VM > Disable Changed Block Tracking hung for ever on a VM with more than one such disk,
  and with several VMs selected it only handled the first
- Selecting an object, then a group in the tree and then the same object again kept
  showing the group's page, and the group was shown under the name of the object
- Exporting an appliance with a dot in its name cut the name at the first dot, which could
  overwrite another export without a question
- VMs made from a custom template with the New VM wizard all got the MAC addresses of the
  template
- VMs made from a default template got no network interface for networks that don't say
  whether they are added to new VMs, such as those made with xe
- The New VM wizard put the disks on the first storage repository it found, which could be
  an ISO library or the local storage of another server, and not on the default one
- Migrating a VM to another pool suggested an arbitrary network for each of its
  interfaces, and offered networks the target server can't use
- The New Pool dialog went back to the first server as the coordinator whenever a server
  connected or changed its state, and made the chosen one a member
- Memory graphs show the memory in use instead of the free memory. The axes of performance
  graphs start at 0 and have units
- Moving a performance graph no longer deletes recorded data on the server, and deleting
  graphs or restoring the default ones asks first
- The migrate wizard only offers storage that the target host can use and that has room
  for the disks
- The migrate wizard no longer sends the networks chosen for an earlier destination after
  going back
- Servers removed from a pool with the Pool menu or a context menu are connected again
  after their reboot
- The context menu of standalone servers has "Add to Pool", "Disconnect" and "Reconnect
  As..."
- Server > "Add to Pool" lists the pools and checks whether the server can join, like the
  context menu
- Standalone servers are shown directly in the tree instead of inside a pool of the same
  name
- Clicking a check box in the Edit Tags dialog works
- Selecting or clearing all VMs of a vApp or snapshot schedule no longer skips some of
  them
- A failed or cancelled storage scan no longer leaves the storage greyed out in storage
  lists and the import wizard
- Storage lists keep the selected storage when the pool changes or new storage appears
- The pool is selected in the tree after adding a server to it
- The mouse wheel scrolls in consoles
- Scrolling over the DVD drive box no longer changes the CD of the VM
- Performance graphs leave a gap where there is no data instead of drawing a line below
  zero
- Reattaching SMB and GFS2 storage opens the right page of the wizard, and storage that
  the wizard can't configure is refused
- SMB storage can be created, scanned and reattached
- "Reattach existing SR" needs a selected storage, and what was found is forgotten when
  the server or path changes
- When some of several LUNs fail, Finish tries only those again
- The Power On tab of the pool properties lists the servers of the pool and saves their
  settings
- New Storage wizard: when several LUNs are selected, each gets a storage repository with
  a name of its own ("name", "name (1)", …) instead of all of them the same name
- Power On settings: parameters can be added to a custom power-on mode
- Options: turning off "Save and restore server connection state" asks for the main
  password if one is required, instead of silently removing the protection
- Changing or turning off the main password no longer loses saved server and VNC passwords
- Disk properties: a disk whose size isn't a multiple of 0.01 GB can be renamed and
  changed again
- The "Use system proxy settings" option works: connections went direct
- Fixed a crash when the properties of a VM are closed right after they were opened
- Properties: after Apply, setting something back to its earlier value is saved, and
  changes that were applied already aren't saved again
- macOS: a saved password that was encrypted with another key is always recognized as
  unreadable
- Network properties: an MTU outside 1500-9216 is no longer changed, and the network
  reconnected, by saving something else
- vApp and snapshot schedule properties no longer offer a folder, tags and custom fields,
  which these objects can't have
- VM properties: the link on the High Availability page opens the HA settings of the pool
- Server properties: an empty iSCSI IQN is refused with a message, instead of being
  ignored
- The dialog for a VM's network interface no longer offers networks of bonded NICs, hidden
  ones and, unless the VM's template allows it, SR-IOV networks
- A warning is shown when the MAC address entered for a network interface already belongs
  to another VM
- XenCache Explorer: removing a server while the window is open no longer leads to a crash
- Cloud config, NRPE, clustering and snapshot schedule pages, the schedules window and the
  window that adds AD users no longer wait forever when the server refuses a request
- The Security page of the properties shows whether servers before 8.2 accept legacy SSL.
  It always showed it as off, so it could not be turned off.
- Moving or migrating several virtual disks copies at most three at the same time, instead
  of all of them at once.
- When changing the roles of several Active Directory users or logging them out fails for
  one of them, the others are still processed, and those whose roles changed are logged
  out. An action with several steps no longer reports its end while later steps are still
  running.
- The memory bars of the VMs on a server's Memory tab and in the memory settings show how
  much memory a running VM uses again; that part of the bar was missing.
- Rotating the pool secret works; the server refused the call because of an extra
  parameter.
- Revert to Snapshot in the context menu always reverts to the snapshot that was clicked,
  also when the list is refreshed while the menu is open. With several snapshots selected,
  only Delete is offered, like in XenAdmin.
- Changing the allowed vGPU types is shown as finished or failed in the history; it stayed
  there as running forever.
- Fixed a crash when something changed on the server while a dialog opened from the GPU
  tab was open.
- The memory overhead of servers and VMs, and the video RAM of vGPU types, are read
  correctly from 2 GB up; the video RAM column was empty or wrong for such types.
- The menus of the Back and Forward buttons list the most recent entry first and go to the
  entry that was chosen.
- Saving a saved search under another name no longer replaces the original.
- A finished VM export is no longer deleted when it cannot be given its final name; the
  message says where the complete file is.
- Deleting a snapshot reports when one of its disks could not be deleted, instead of
  leaving the disk behind unnoticed.
- Choosing a tag from the list in a Tags search condition works, and the condition can
  also be 'Are empty' or 'Are not empty'.
- The GPU tab shows the allowed vGPU types as soon as they are changed, and unchecked GPUs
  stay unchecked when something else changes on the server.
- The date filters 'Last 24 Hours' to 'Last 30 Days' of the Events page no longer hide
  what happens after they were chosen.
- The first shared storage of a pool is also used for suspend images and crash dumps, and
  storage that is attached instead of created reliably becomes the default as well.
- Operating system names of Windows VMs are shown without disk paths and without
  'Microsoft'.
- The 'Operating System' search condition offers the operating systems of the VMs.
- A search that is open or being edited is no longer replaced by the default one when the
  selected object changes on the server.
- Creating a pool or adding a server to one works after the server password was changed in
  the application, without reconnecting first.
- A new pool no longer keeps the local storage of its coordinator as default storage and
  for suspend images and crash dumps.
- Creating a VM fails with an error if its installation disc cannot be inserted, instead
  of leaving a VM without the disc.
- The snapshot tree shows the current state of the VM (Now) also if the VM is based on a
  snapshot.
- Changing the position of a disk of a running VM no longer leaves the disk unplugged.
- A new VM keeps the virtual GPUs of its template when another one is added in the wizard,
  and an error is shown if they cannot be created.
- Creating shared storage is no longer undone if a server of the pool is offline or still
  booting.
- An operation is no longer reported as successful if the connection to the server drops
  while it waits for the result.
- Search results show the load of all servers of a pool and their VMs, not only of the
  coordinator.
- Sorting search results by memory uses the memory that VMs really use.
- Creating a pool no longer reports a failure for a server that has joined.
- Bonding a NIC no longer takes the name of a VLAN interface on it away.
- Remove Host is only offered for servers that aren't connected and for coordinators, and
  it says what will be removed.
- Reverting to a snapshot offers to take a snapshot of the current state first. It no
  longer crashes if the snapshot is deleted in the meantime.
- Cancelling the detaching of a storage repository stops it and is no longer reported as a
  success.
- Cancelling the repair or attaching of a storage repository, or the removal of a bond, no
  longer lets the remaining steps go on.
- Shutting down a server warns if it is the coordinator of a pool or runs a storage
  virtual appliance.
- The tabs of a deleted object no longer stay on screen.
- An SR-IOV network that can't be enabled on all servers of a pool is no longer reported
  as created successfully, and creating it can be cancelled.
- Opening the VM menu no longer disables Shut Down and Reboot for a selected server.
- The Performance page no longer goes on loading data after another object is selected.
- Destroying, forgetting and reclaiming freed space work for several selected storage
  repositories, and Destroy is available exactly when the server allows it.
- Installing a server certificate is no longer reported as failed if the server drops the
  connection while it starts using the certificate, and no longer as successful if that
  couldn't be checked.
- Repairing a GFS2 storage repository also brings back servers that are missing from the
  cluster.
- The New Network wizard no longer changes a VLAN number while it is typed. A number that
  is in use is reported instead.
- Going back in the HA wizard no longer resets the restart priorities, start order and
  delays of the VMs.
- Cancelling an operation that runs with another user's login now also stops it on the
  server.
- Importing OVF/OVA packages and disk images, downloading and decompressing show their
  progress again.
- Disconnecting a server is remembered at once, not only when the program is closed
  normally.
- Detach Storage Repository can be used in the Storage tab of a server.
- Many long operations at once, such as exports, no longer stop all other operations and
  consoles until one is finished.
- Servers with bonded network interfaces are no longer offered for joining a pool, which
  the server always refused.
- Live migration of disks is only offered for storage whose driver supports it.
- OVF/OVA packages that only mention encryption, for example in the licence or a name, can
  be imported.
- Closing a console while it connects to the VM's own VNC server or asks for its password
  no longer crashes the program.
- Answering the certificate question of a console after more than 30 seconds no longer
  crashes the program.
- Invalid sizes sent by a console's server no longer crash the program or leave the
  console stuck.
- Typing or moving the mouse while a console connects no longer breaks the connection.
- The console of a VM with its own VNC server can be switched back to the text console at
  any time.
- The SSH button of the console works on macOS.
- The search editor no longer loses the cursor while typing, conditions on the IP address
  can be chosen, and a changed search keeps its name, sorting and columns.
- The drive selected on a VM's Storage tab stays selected when something changes.
- Search results are updated while they are shown.
- The vApps view lists only VMs that are in a vApp, and also vApps without VMs.
- Shared ISO libraries count as remote storage in searches and in the tree.
- Searching for an IP address no longer finds addresses that only start with it, and
  patterns such as 10.0.0.* work.
- Opening the Performance tab no longer makes uptimes and event times wrong, by days for a
  VM that was shut down long ago.
- Colors chosen for performance graphs are used and saved, and those chosen in XenCenter
  are shown.
- Values with several lines on the General tab and the descriptions of expanded alerts are
  shown completely.
- IP addresses on a VM's Networking tab appear as soon as the VM reports them.
- The link for a new CD/DVD drive uses a position where VMs find the drive, and can be
  used again after a failure.
- Servers whose cluster network has its own network card can join a clustered pool.
- Failed paths are reported for all storage whose driver supports multipathing.
- A console no longer treats a refused connection to the guest's own server as made, which
  macOS can report.
- Storage throughput alarms show the right values instead of ones a million times too
  small.
- Performance graphs that show more than two days have dates on their axis instead of only
  the time of day.
- Servers can be added by their IPv6 address, with or without a port ("fe80::1",
  "[fe80::1]:8443").
- The graphical console of a PV VM is connected again after the VM was shut down and
  started.
- The Networking, storage, NICs, Snapshots and Users tabs keep the selected rows and the
  scroll position when they are refreshed.
- The NICs, Physical Storage and SR Storage tabs follow changes of the interfaces, storage
  connections and disks that they show.
- The General tab is refreshed when the metrics, guest tools, storage connections,
  certificates or updates that it shows change.
- Searches for objects in a folder also find folders, and empty folders are shown in the
  Folders view.
- The Folders view shows folders inside their parent folders instead of all of them next
  to each other.
- The Search tab shows the contents of the selected folder instead of the overview of
  everything, without its parent folders.
- New VM: the installation address is passed on for paravirtualized templates, BIOS
  strings of a host can be copied, and an emptied home server or emptied kernel arguments
  are no longer those of the template.
- Imported OVF packages keep the CD drives, the start order and the delays of their VMs,
  and all VMs are started if there is no vApp.
- Linux VMs that were created from a Windows template are no longer taken for Windows
  because of their distribution.
- The status of the guest tools is shown correctly: drivers and management agent of
  Windows VMs, outdated tools, and VMs that aren't running or were just started.
- Copy and Move VM no longer assume that a VM belongs to a home server that isn't running.
- Network cards that are already unplugged can be deleted and changed.
- With several servers, search results and the views of the resource tree have each group
  once and are sorted across all servers.
- Performance graphs continue after a server stopped answering a request.
- With too many consoles open, the one that wasn't used for the longest time is closed.
- Changing to "Not in a folder" and back in the Change Folder dialog no longer removes the
  object from its folder.
- The list of snapshots shows their sizes and can be sorted by them.
- The context menu of a VM's network interface only offers what is possible.
- Names from the server are no longer shown as formatted text on the Snapshots, HA and
  Active Directory tabs.
- Removed three options of the New VM wizard that had no effect: full copy, thin
  provisioning and shortcut in the inventory.
- After removing a server from a pool, the application waits on macOS too until it can be
  reached again.
- GPUs are shown with their names in the resource report and on the GPU tab.
- If the server refuses to give a GPU to a VM, an error is shown.
- Servers are added to a pool by the coordinator's own address, not by the one that was
  entered to connect to the pool.
- A search that was opened from a group of object types can be edited and saved with its
  filter.
- Saving performance graphs no longer blocks the window, and an error is shown if it
  fails.
- The console can connect to VMs that only have an IPv6 address.
- Force Shut Down and Force Reboot are always listed in the VM menu.
- The Storage tab of servers and pools sorts sizes by their value, shows the names of the
  storage types, and shows hidden storage if hidden objects are shown.
- The General tab remembers when all sections were collapsed.
- Buttons with a menu, like the saved searches, can be opened with the keyboard.
- Connecting to a server again right after cancelling works, even if the server hasn't
  answered the first attempt yet.
- A server certificate that was installed successfully is no longer reported as failed.
- The console tab of storage with a driver domain shows the console of that VM.
- A data source that is added to a performance graph shows its history right away.
- The selected group stays selected in the tree when something changes.
- Servers that are down only show the General and Search tabs, because the others need a
  running server. The tabs change when the server goes down or comes back.
- The context menu of snapshots can create a VM, and the one of pools can create storage,
  add a server and reconnect as another user.
- Ctrl+E exports the selected VM again. It was assigned to two menu entries, so it did
  nothing.
- Alerts about snapshot schedules say which schedule they are about.
- An error is shown if storage is attached but can't be renamed, and a bond that can't be
  created no longer leaves a hidden network behind.
- Detaching several disks no longer crashes if the VM disappears meanwhile.
- Search results sorted by uptime or IP address are in the right order; they were compared
  as text, so 10 days came before 2 days.
- Searches for the objects of a server find the virtual disks on its local storage.
- A search for the objects on one network, grouped by network, no longer lists the other
  networks of these objects. The same goes for servers, storage and other related objects.
- Cancelling "Custom..." in "Search for" keeps the types that were searched for before.
- Back and Forward also go through the tabs that were opened, and return to the tab an
  object was left on.
- Hidden storage no longer makes visible storage of the same kind look disabled.
- What is in the clipboard when a console connects can be pasted in the VM right away,
  without copying it again.
- The tooltip of the button that undocks a console says "Dock" while the console is
  undocked.
- Closing a console right after ejecting a DVD no longer crashes.
- The GPU placement policy can be changed in the properties of a standalone server.
- Selecting something else right after opening the storage tab no longer crashes or scans
  the wrong storage.
- The Snapshots tab only shows progress for the VM whose snapshot is being taken or
  reverted.
- When several objects are selected in the tree, only the Search tab is shown, as the
  other tabs were about one of them only.
- The General tab shows the name of the default storage, the number of CPU sockets of a
  pool, readable storage types and how the memory of a server is really used.
- The migration network of a pool is shared with Xen Orchestra: each uses what was chosen
  in the other.
- The Delete key no longer works as Backspace in some consoles on Linux.
- The Menu, Scroll Lock and Windows keys work in consoles that don't use scan codes, and
  keys that can't be sent there no longer send an invalid code.
- The same pool can no longer be added twice under different addresses. A message says
  that you are already connected to it.
- The window closes immediately on exit, even if a server doesn't answer.
- The Custom Fields view groups the objects by field and value.
- The page of a disconnected server is replaced by its pool or server once it is
  connected.
- Each reconnect no longer leaves a thread and a connection to the server behind.
- vApps in the vApps view have their commands, such as Start and Shut Down.
- The window doesn't freeze while servers are checked for starting, resuming or migrating
  VMs.
- Commands for VMs, disks and storage are disabled while another action is using them.
- The storage and VM wizards say what is missing, name new disks after the VM and keep to
  the memory limits of the template.
- The button and the options for Remote Desktop consoles are shown disabled until such
  consoles are supported. The button no longer turns Remote Desktop on inside the VM.
- Removed two options that had no effect: confirming the dismissal of updates, and the
  authentication method of the proxy, which is chosen automatically.
- Properties dialogs no longer sometimes stay open after the changes were saved.
- Activating, deactivating or detaching disks can no longer crash at the end of the
  operation.

## [v0.2.0-beta] - 2026-11-26

### Added

- Active Directory Users tab for pools and standalone servers: join or leave a
  domain, add and remove users and groups, change their roles and log them out
- VM snapshot schedules: the VM Snapshot Schedules dialog with run history, the
  New Snapshot Schedule wizard, schedule properties and the Assign to Snapshot
  Schedule menu
- Manage vApps dialog, New vApp wizard and Assign to vApp menu; vApp properties
  now include the VMs and their startup sequence
- Alerts for servers with a missing or duplicate iSCSI IQN, with an Edit IQN
  link that opens the server's properties
- Pool and standalone server properties have C#'s Clustering page for enabling
  corosync clustering (needed for GFS2 storage)
- Pool and standalone server properties have C#'s NRPE monitoring page (xapi
  23.27.0 or later, local root or Pool Admin)
- VM properties have C#'s Cloud-Config Parameters page for CoreOS VMs and
  templates on pools with container support
- VM properties have C#'s USB page, with the Attach USB dialog, for passing host
  USB devices through to HVM VMs
- SR properties have C#'s Read Caching page for storage types that support it
- Saved searches: save the current search to a pool (XenCenter-compatible, so
  XenCenter sees it too), delete it, pick saved and built-in searches from the
  Search tab and navigation pane, and export or import .xensearch files (File >
  Import Search...).
- Search editor: custom fields can be searched, as in C#. Each custom field
  appears as a condition (text fields with contains/starts with/...; date fields
  with before/after/on and recent periods), and the list follows custom fields
  as they are added or removed.
- Search editor: conditions on related objects work, as in C#. Choosing "Pool",
  "Server", "VM", "Network", "SR", "Virtual Disk", "VM Appliance" or a folder
  adds a condition for that object on the same line, including "Is" to pick one
  object. Switching a condition to "All/Any/None of the following" keeps it as
  the first entry, a new "Select a filter..." row appears as rows are used, and
  conditions that stop applying are removed when "Search for" changes.
- Email notifications page in Pool Properties (and Server Properties for a
  standalone server): send performance alert emails to an address through an
  SMTP server, in English, Chinese or Japanese, as in C#.
- vTPM manager (VM > Trusted Platform Module Manager..., the VM right-click menu
  and the General tab's Trusted Platform Module row): attach, remove and inspect
  vTPMs of UEFI VMs, as in C#.
- General tab: VMs show their boot mode (BIOS, UEFI or UEFI Secure Boot, in red
  when the pool lacks UEFI certificates), servers booting over multipath show
  how many boot paths are active, and running VMs list their read-cached disks
  or why read caching is off, as in C#.
- General tab: the Tags and Folder rows have "View tag..." and "View folder..."
  right-click items that show a search for that tag or folder, as in C#.
- The title bar shows "Filters are ON" or "Filters are OFF" on the Alerts and
  Events pages, as in C#.
- Quick Create (Templates menu and template context menu), as in C#: creates a
  VM named "<template> (n)" from an instant template and starts it straight
  away. The menu item used to show "Not Implemented". While the VM is being set
  up it is kept out of the tree, as the New VM wizard now also does.
- Full screen consoles, as in C#: the Fullscreen button or the configured
  shortcut (Ctrl+Alt by default, Ctrl+Alt+F, F12 or Ctrl+Enter) shows the
  console on the whole screen with C#'s connection bar (console name, pin and
  exit buttons; unpinned it slides away until the mouse touches the top edge)
  and a fading "Press ... to exit full screen mode" hint. The default Ctrl+Alt
  shortcut previously did nothing.
- Undocked VM consoles have C#'s lifecycle button in the header bar, with Shut
  Down, Reboot, Suspend, Force Shut Down and Force Reboot (whichever are
  currently possible); host consoles offer Shut Down and Reboot of the server.
- The client now writes an application log file, like C#'s, and Help > View
  Application Log Files opens its folder (the multipath alert's View Log Files
  link does the same). A new Logging page in Options can turn the log off,
  include debug messages, and cap its size (10 MB by default, spread over the
  log and two backups). Messages are written in batches every few seconds to
  keep disk writes low, and console session cookies are masked.
- Added C#'s status bar buttons for tasks in progress, failed tasks and alerts.
  Each shows its count only when it is above zero and opens the Events or Alerts
  page when clicked.
- Added C# fix actions to the alert Actions menu: HA Settings for HA alerts,
  Repair Storage for failed storage plugs, Alarm Settings for performance alarms
  (opening the Alerts page of the affected host, VM, or SR), and Install
  Certificate for expiring host certificates. The menu also gained Copy, and
  Dismiss is only offered when the alert can be dismissed.
- Added the snapshot schedule panel to the Snapshots tab, showing whether the VM
  is part of a snapshot schedule.
- Alerts now show C#'s friendly titles and descriptions (for example "host1:
  Server failed" / "Server 'host1' has failed.") instead of raw message codes,
  and the Location column shows the pool or server name instead of an object
  UUID. Performance alarms have their own titles, such as "CPU Usage Alarm".
- Failed login attempt alerts now summarise the attempts: totals, attempts from
  unknown sources, and the most common sources with IP address, attempt count,
  last attempt time, username, originator and user agent.
- Disk data merge (leaf coalesce) alerts now name the disk and its VM, for
  example "Data merge for VDI 'disk0' of VM 'vm1' has completed."

### Fixed

- Added console scrollbars when Scale to fit is disabled, including fullscreen,
  so guest desktops larger than the available space remain accessible. Guest
  resolution changes now preserve the selected scaling mode.
- Building with Qt 5 on Linux failed in the NRPE actions
- Adding a server without Active Directory to a pool that uses it now asks for
  domain credentials and joins the server to the pool's domain, as XenCenter
  does
- Renaming a vApp or changing its description in its properties is saved again
- Connecting to a pool member whose pool is already connected now says so
  instead of offering to connect to the coordinator, and the offer uses
  XenCenter's wording
- Connection errors no longer report a wrong password when the server gave no
  reason, no longer repeat an earlier attempt's reason, and declining to connect
  to the pool coordinator shows no extra error
- Tasks on a server, or on its VMs and storage, now show when filtering events
  by the server's pool
- The console's Enable Remote Desktop button now asks the VM to turn Remote
  Desktop on
- After a server joins a pool its separate connection is removed, and the pool's
  default storage is cleared if it was local storage, as XenCenter does
- Search results sort by the chosen column's value, as in XenCenter, instead of
  by cell text, and the order applies to groups too; searches over several pools
  no longer list results once per pool
- Rebooting servers now warns when a server runs a storage virtual appliance,
  and a failed reboot is reported in Events instead of a separate message box
- The Take VM Snapshot dialog no longer has the quiesce option; servers since
  XenServer 7.6 don't support quiesced snapshots
- The Take VM Snapshot dialog hides quiesced snapshots on servers that no longer
  support them and explains unavailable snapshot types by the VM's tools state,
  like C#
- The yellow notes in network properties are readable in dark mode
- On macOS, dialog fields stretch to the window width and forms are
  left-aligned, as on Windows and Linux, instead of narrow boxes in the middle
- The memory and disk size search conditions use XenCenter's "bigger than",
  "smaller than" and "is exactly"
- Older saved searches with conditions such as "Pool is", "Server is", "Network
  uses" or "Disks attached to" load into the search editor instead of an empty
  condition
- The folder breadcrumb above search results shortens long paths to fit, uses
  XenCenter's separator icon, and clicking a parent folder searches it
- Folders use XenCenter's folder icon in the tree, search and menus, and the
  Folders button and New Folder command have an icon again
- Ctrl+F puts the cursor in the navigation pane's search box, not just the tree
- Consoles are rebuilt when the automatic switch to Remote Desktop is turned on
  or off in Options
- The search panel's "Search for" list shows an icon for each object type
- The HA column in search results shows each VM's restart priority, a pool's
  failure tolerance and the heartbeat SR instead of always "--"
- The Migrate to Server, Start on Server and Resume on Server submenus in the
  main VM menu on macOS no longer stay stuck at "Updating..."
- After New Pool, the servers that joined are no longer kept as separate
  connections in the tree and the server list, as in XenCenter
- Alerts can only be dismissed by users whose role allows deleting messages, as
  in XenCenter, instead of failing on the server
- Selecting pools and standalone servers together offers Disconnect, Reconnect
  and Edit Tags in the context menu, as XenCenter does, and Disconnect then
  disconnects all of them
- Failed snapshot schedule alerts and Workload Balancing placement reasons show
  readable error messages instead of raw XenAPI error codes
- Changing an SR-IOV network to another NIC, VLAN or to an internal network
  removes its SR-IOV configuration, as XenCenter does, instead of leaving it
  behind
- Switch to Graphical Console works for VMs running their own VNC server, as in
  XenCenter: the app finds the server, asks for its password when needed
  (remembered per VM, saved with the session) and goes back to the text console
  if you cancel; the VNC client now answers password challenges correctly and no
  longer stalls when the server's handshake arrives in pieces
- Consoles check the user's role like XenCenter: a user whose role may not open
  a console sees which roles may, instead of a console that fails; the host
  console opens dom0 and the driver domain console its storage driver domain on
  hosts that have one; Open SSH Console uses the logged-in user's name instead
  of root
- Back and Forward return to tag and folder searches, as XenCenter does, and
  clicking the selected object in the tree while a search is shown brings its
  tabs back
- Changing a network's MTU, bond mode or load balancing algorithm in its
  properties is saved again, and the network is replugged so a new MTU takes
  effect, as XenCenter does; the MTU can be changed while VMs with I/O drivers
  are running
- Opening a console or performance graphs on a pool member of an XCP-ng 8.2 pool
  no longer asks to trust the member's default certificate
- Rebooting or restarting the toolstack of a pool coordinator, or installing a
  server certificate, now drops and reconnects the connection straight away, as
  XenCenter does, instead of treating it as live until the event stream failed;
  operations on a connection lost unexpectedly are cancelled
- Install Guest Tools inserts the guest tools ISO (XCP-ng: guest-tools.iso) into
  the VM's CD drive, repairing an unplugged tools SR first, and shows the
  install commands for Linux guests; it used to show a "Not Implemented" message
- Custom fields work like XenCenter's: they are defined pool-wide (New Custom
  Field... and Delete on the Custom Fields page update the pool's list, and
  deleting a field clears its values), the page shows every defined field with a
  text or date-and-time editor, and the General tab lists only defined fields
- New VM from Snapshot opens the New VM wizard with the chosen snapshot
  selected, instead of the first template
- Crash when clicking a group in the navigation tree of a saved search, and
  possible crashes in the Tags, Folders and vApps views or while filtering them
  with the search box
- Search conditions read the same values as C#, so conditions on values held by
  related records now match: Operating System, Start Time, Tools Status, Memory
  and HA Restart Priority never matched before. Enum conditions offer the C#
  choices (for example "Fully optimized" for tools status), and date conditions
  offer "is today", "was yesterday", "is this week", "was last week", "is
  before", "is after" and "exactly matches", matched as in C#.
- Search "Group by" works as in C#: grouping by operating system, power state,
  tools status, HA restart priority, read caching, Windows Update capable,
  network, SR, virtual disk, VM, vApp and custom fields now groups by those
  (before, most of these silently grouped by type). Only groupings relevant to
  what is searched for are offered, related-object groupings keep their
  pool/server/VM order, buttons can be dragged to reorder, and a search's
  grouping is shown when it is opened.
- The "Tags" search condition lists the tags in use; its list was always empty.
- Searching by a date custom field set in XenCenter now matches; the stored date
  format was not recognised.
- The search editor lists conditions by their names ("Name", "Power State",
  "Pool") instead of internal identifiers, and no longer lists "In Any
  Appliance" twice.
- Search conditions that look at related objects now work, as in C#: "Pool",
  "Server", "VM", "Networks", "Storage" and "Disks" conditions never matched (or
  matched the object itself), and an "All of" group returned nothing while one
  of its rows was still "Select a filter...".
- The client now builds objects for every server class it receives, as C# does.
  Sixteen classes were never turned into objects, so code that looked them up
  got nothing. Among the effects: vApp Start/Shut Down could not find their
  vApp, vApps were missing from views that list them, "Reclaim freed space" was
  never offered for storage that supports it, and clustering and pool-join
  checks saw no clustered servers.
- Pool and Server Properties show the same pages as C#: Security only before
  XenServer 8 (Stockholm), Live Patching only before the Cloud release,
  Networking only with the vSwitch backend, and no Performance Alerts page for
  pools. A standalone server's properties now include these pool-wide pages and
  its GPU page, which the server dialog left out.
- The General tab now shows the Trusted Platform Module row for VMs with a vTPM.
  The client received vTPM records but never turned them into objects, so VMs
  always looked as if they had no vTPM.
- The General tab's read caching status now uses the per-server state the
  storage manager reports, as C# does; it could say "Enabled" when the VM was
  not using read caching.
- VM > Send Ctrl+Alt+Del is now only enabled while the Console tab shows a
  running VM, as in C#.
- The Memory tab now also updates when a VM's guest agent reports changes
  (ballooning support, the Edit button), batches bursts of changes into one
  redraw, skips redraws while hidden and, on a server, hides VMs that are hidden
  in the tree, as in C#.
- If the New VM wizard fails while creating a VM, the half-created VM and its
  disks are now deleted, as in C#, instead of being left behind.
- While a server is being added to or removed from a pool it is hidden from the
  tree, as in C#, and shown again if the operation fails.
- Starting the VM at the end of the New VM wizard now shows the HA warning and,
  if the VM can't boot, the boot diagnosis, like VM > Start. The start no longer
  depends on the wizard's own progress, which could cancel it once the wizard
  finished.
- Deleting a VM together with its snapshots now also deletes the snapshots' own
  disks, as in C#.
- Templates created from a snapshot are now marked as instant templates, as in
  C#, so Quick Create is offered for them.
- VM > Uninstall VM now deletes the VM through the usual delete confirmation
  (choosing which disks and snapshots to remove), as in C#, instead of showing a
  "Not Implemented" message.
- The console tab now follows changes like C#: the CD drive list updates when
  drives are added or removed, host and storage driver domain consoles pick up
  renames, the SSH button follows IP address changes after the VM boots, and
  "Click here to start it" / "resume it" is only offered when a host that can
  run the VM is enabled, updating as hosts are enabled or disabled. Deleting a
  VM whose console is undocked closes the undocked window.
- Undocked consoles: closing the window now puts the console back into the
  Console tab instead of leaving it in a hidden window, minimizing pauses the
  console again, a remembered position that is now off-screen (for example on a
  disconnected monitor) is ignored in favour of a centred window, the "Preserve
  scale when console is undocked" option takes effect, and an open undocked
  console no longer keeps the application running after the main window closes.
- Opening a console on a pool member no longer asks to accept that member's
  security certificate. Certificates the pool itself reports for its hosts are
  trusted automatically, since they come over the already accepted connection.
- VM consoles are faster and closer to C#: screen updates use the compact
  CopyRect, RRE and CoRRE encodings instead of raw pixels only and are drawn row
  by row; the guest's mouse cursor is shown as the local pointer instead of
  being drawn into the picture; and HVM guests get physical key scan codes (QEMU
  extended key events) so non-US layouts and AltGr behave like the guest
  expects. Keys held when the console loses focus are released.
- VM consoles now follow guest resolution changes, e.g. while a VM boots. The
  console only told the server it understood raw pixel updates, so the server
  could not announce a new screen size and the console kept the old one, showing
  only the top part of the screen until the tab was reopened.
- Options > Consoles "Enable clipboard and printer redirection" now controls
  clipboard sharing with VNC consoles, as in C#. The clipboard was always shared
  in both directions, and the option was disabled in builds without FreeRDP. The
  console's clipboard text is also no longer written to the debug log.
- Security: server TLS certificates were never checked. Every connection (API,
  console, import/export, performance data) accepted any certificate, so an
  impersonated server would have received the login password. Certificates are
  now handled as in C#: ones trusted by the system are accepted; any other is
  trusted on first use after a "New Security Certificate" prompt, remembered per
  server, and a later change triggers a "Security Certificate Changed" warning.
  The Options > Security settings for both warnings now take effect. Expect one
  prompt per server the first time you connect after updating.
- OVF/OVA and disk image imports now keep the new VM hidden until it is fully
  set up, as in C#, and destroy the partly imported VM when an import is
  cancelled or fails part-way (OVF/OVA imports could leave it behind).
- The notifications button and its Alerts and Events entries now show unread
  counts again, e.g. "Alerts (3)" and "Events (2 errors)" with the Events error
  icon; the counts were never updated. The title of an open Alerts or Events
  page follows the count.
- The Alerts, Events and Updates entries in the notifications pane and the title
  bar of those pages now show C#'s icons. They used desktop theme icons, which
  are missing on macOS and Windows, and the title bar referenced images that did
  not exist.
- View > Show Hidden Objects now works in the tree and searches. Hidden VMs,
  SRs, disks and networks are left out unless it is enabled (they used to be
  always shown, grayed), and, as in C#, internal and temporary objects, memory
  and tools SRs, missing or unmanaged disks, vTPM templates when vTPM is not
  licensed, and VMs or local SRs whose server is offline are always left out.
- The VM network tab now uses the VM's own limit on network interfaces (from its
  template's restrictions) instead of always allowing 7, and shows the C# error
  when the limit is reached.
- The VM network tab now shows interfaces on the guest installer network when
  hidden objects are shown, as in C#.
- VM reboot and shutdown operations now record the VM's server and pool, so
  their Events history entries show where they ran, and use C#'s titles such as
  "Rebooting VM 'vm1' on 'host1'" and "Suspending VM 'vm1'".
- Reducing vCPUs on a running VM now fails with C#'s message, which includes the
  current vCPU count.
- Fixed dismissed alerts reappearing after reconnecting. Dismissing now deletes
  the messages on the server, in one call on xapi 22.19.0 and newer; alerts
  reappear if the deletion fails. Alerts can no longer be dismissed while their
  connection is disconnected.
- Repair Storage now handles several selected storage repositories at once.
- The Scheduled snapshots view option is now hidden only when the license does
  not allow snapshot schedules.
- Restored fixed-height navigation buttons and their icons, with buttons moving
  progressively into the bottom icon row as the tree splitter is dragged down.
- Fixed Attach Disk showing unmanaged snapshot-chain base disks and other
  ineligible disks. Matched C# sharing, read-only, HVM, and
  storage-accessibility rules, with eligibility refreshed as disk and storage
  metadata changes.
- Restored OS icons, template category labels, and C# ordering in the New VM
  wizard: custom templates first, newer names first within each category, and
  hidden templates last. Explicit template selection now also accepts UUIDs.
- Fixed snapshots marked as templates showing template icons and appearing as
  templates in Infrastructure view; snapshot classification now takes
  precedence.
- Fixed built-in and custom templates sharing a cached icon, and matched C#'s
  built-in template detection using the presence of the `default_template`
  marker.
- Restored tree double-click actions for starting or resuming VMs, creating VMs
  from templates, reconnecting disconnected hosts, and powering on eligible
  hosts.
- Fixed new and attached VM disks skipping free device positions, and restored
  the reboot notification when a newly created disk cannot be hot-plugged.
- Restored the HA warning when starting or resuming protected VMs that cannot
  run on every host, with confirmation before clearing their HA restart
  priority.
- Fixed recovery from closed API connections in long-running sessions and
  restored heartbeat monitoring after connection and reconnection.
- Fixed failed host eligibility checks being treated as successful, which could
  incorrectly enable unavailable hosts in Start on Server and related menus.
- Fixed several storage and VM settings operations using the primary connection
  instead of their action's dedicated session.
- Fixed Home Server operations with multiple VMs selected to check and use each
  VM's own home server instead of the first selected VM's home server.
- Fixed potential crashes from host eligibility checks finishing after a VM
  operation menu was closed or reopened.

## [v0.1.0-beta] - 2026-11-14

### Added

- Added an optional snapshot exportability setting that clears `is_a_template`
  after creation for use with `xe vm-export`. Template creation from these
  snapshots explicitly marks the clone as a template.
- Added VM and appliance import/export wizards, including XVA, OVF/OVA, gzip,
  URL-based imports, OVF validation, and the supporting upload/download flows.
- Added host TLS certificate installation and management.
- Added an AppImage packaging script and CMake build files.
- Added ARM64 and RISC-V cross-builds and Debian release packages to CI.
- Added advanced and simplified CPU/memory modes to the New VM wizard, with the
  selected mode remembered between runs.
- Added clickable object references to XenCache Explorer.
- Added adjustable, persistent font sizing to the debug window.

### Changed

- Reworked the New SR wizard, including an NFS version selector, clearer empty
  field descriptions, and a Test Connection action only where XAPI supports it.
- Made dialogs more compact and improved tree expansion-state preservation and
  tree refresh performance.
- Improved context-menu property actions, including template properties.
- Improved the reconnect menu and connection-in-progress presentation.
- Deduplicated IP addresses in the networking copy menu and tree view.
- Join Pool is no longer offered for hosts that are already pooled or restricted
  from pooling.
- Removed the deprecated Qt 5 macOS CI build while retaining Qt 5 compatibility
  fixes for other supported builds.

### Fixed

- Fixed removing a disconnected host, including deletion of its saved profile
  and all corresponding live connection objects.
- Fixed a crash caused by tabs retaining objects from a removed connection.
- Fixed Enter Maintenance Mode enablement and state handling.
- Fixed snapshot-page refresh/selection glitches.
- Fixed reconnecting hosts appearing connected before their initial cache was
  ready.
- Fixed Windows builds and several Qt 5 build regressions.

## [v0.0.6-alpha] - 2026-04-03

### Added

- Added VM template copying.
- Added support for selecting a dedicated migration network through the
  `xo:migrationNetwork` pool setting.
- Added the generated XAPI method reference documentation.

### Changed

- Completed pool-join validation rules.
- Removed the redundant manual refresh action from the live snapshots view.
- Added pool management-interface information and sorted hosts in storage
  details.

### Fixed

- Fixed VM creation failing when more than 16 VDIs were requested.
- Fixed migration over a dedicated network failing with `VDI_NOT_IN_MAP`.
- Fixed udev-backed SRs being incorrectly hidden as tool-created SRs.
- Fixed host CPU usage display and the advanced pool settings layout.
- Fixed intermittent VNC failures caused by discarded buffered tunnel data and
  enabled retry handling after unexpected console disconnects.

## [v0.0.5-alpha] - 2026-02-27

### Added

- Added folders and tags to the organization tree, including drag-and-drop where
  supported.
- Added High Availability management and GPU configuration/status pages.
- Added certificates and pool CPU information to the General tab.
- Added Linux console special-key controls.
- Added RBAC checks to most actions.
- Added CSV export to table context menus and the search panel.
- Added multi-select deletion for snapshots and disks, and multi-disk move
  support including online disk migration.

### Changed

- Made property changes asynchronous so dialogs no longer freeze while applying
  common edits.
- Added MB/GB selection to memory dialogs.
- Expanded the tree with disks, snapshots, and networks; improved grouping,
  icons, context menus, multi-selection persistence, and scroll preservation.
- Enabled sorting throughout tables and improved SR picker ordering and refresh
  behavior.
- Hid snapshot/template-inapplicable tabs and reduced event-list noise by
  default, with a Show All Events option.

### Fixed

- Fixed host and VM uptime parsing and display.
- Fixed New VM affinity-host storage selection and GPU-page crashes.
- Fixed SR allocation and multipath information.
- Fixed VM-to-template UI freezes and unsafe cross-thread UI callbacks.
- Fixed HBA LUN discovery in the New SR wizard.
- Fixed ghost or never-finishing tasks in the event viewer, especially on Qt 5.

## [v0.0.4-alpha] - 2026-02-10

### Added

- Added RPM and Enterprise Linux packaging support.
- Added encrypted credential storage protected by a master password, with
  independent settings for saved servers, saved passwords, and auto-reconnect.
- Added command-line options and a build option to disable cryptography.
- Completed the New Network wizard, including bond creation.
- Added missing server commands for password changes and control-domain memory.
- Added an initial live performance metrics view.
- Expanded the New SR wizard and added proxy, console, display, and confirmation
  settings.

### Changed

- Completed network and VDI property dialogs and improved host, VM, pool, memory,
  NIC, event, and notification views.
- Added multi-selection and sorting to storage/network tables and standardized
  size formatting.
- Made operation tracking cover actions consistently so progress is visible in
  the event view.
- Updated SR filtering in the VM storage picker to account for the VM's home
  host.

### Fixed

- Fixed infrastructure-tree sorting by name rather than opaque reference.
- Fixed event polling, recovery-mode boot, pool creation/join behavior, and host
  power/performance controls.
- Fixed missing VM and server menu entries and restored accidentally removed
  menus.
- Fixed Qt 5 and Windows build regressions.

## [v0.0.3-alpha] - 2026-01-24

### Added

- Added migration-aware VM context menus and a cross-pool migration wizard.
- Added VM move/copy dialogs and the Reclaim Freed Space storage command.
- Added missing host power actions, WLB integration, and host RBAC rules.
- Added basic unit-test infrastructure.

### Changed

- Reworked tree and toolbar multi-selection around a central selection manager.
- Brought VM and host memory views, General tabs, property dialogs, and context
  menus closer to the original XenAdmin behavior.
- Added resident-VM memory details and improved ballooning controls.
- Showed homeless VMs directly under their pool.
- Updated Debian packaging for Debian 12/13 and Ubuntu, including distribution
  names in package artifacts.

### Fixed

- Fixed VNC key auto-repeat and dark-mode property-dialog colors.
- Fixed VM CPU property hints, session/NIC tabs, and several previously unwired
  menus.
- Fixed rare shutdown crashes from actions completing after the main window was
  destroyed, plus related Qt 5 callback crashes.

## [v0.0.2-alpha] - 2026-01-10

### Added

- Added universal macOS DMG and Windows packaging support.
- Added cross-pool VM migration with a dedicated SR picker.
- Added the SR repair flow, Restart Toolstack command, and missing View menu
  options.
- Added a XenCache Explorer for inspecting low-level cached XAPI state.
- Expanded the New VM wizard with diskless VM creation, network/disk context
  menus, and corrected disk/CD provisioning.

### Changed

- Reworked snapshots to match the original client, including multi-selection.
- Rebuilt the navigation tree using the original search/grouping model, with
  alphabetical child sorting.
- Completed network properties and improved network/NIC editing.
- Completed more of the login flow, including server version, user, and role
  information.

### Fixed

- Fixed migration-wizard crashes, VM-interface property activation, and default
  SR icons.
- Fixed SR detach/attach behavior and several incorrect API calls.
- Fixed an infinite loop involving a selected disconnected host and hardened
  asynchronous operation ownership against memory corruption.
- Fixed host shutdown crashes, guest-tools reporting, toolbar refresh, and ISO SR
  discovery.

## [v0.0.1-alpha] - 2026-01-01

### Added

- Published the first working alpha of the C++/Qt XenAdmin port.
- Added parallel server connections and a XenObject-based connection/cache model.
- Added search, events, alerts, notifications, friendly XAPI errors, and status
  reporting for failed actions.
- Added host, VM, storage, memory, console, pool, and application preference
  views, plus the New SR and VM properties dialogs.
- Added Linux and macOS packaging scripts and CI builds for Qt 5 and Qt 6.

### Changed

- Aligned login, tab, tree, command, storage, search, and property-dialog behavior
  with the original C# XenAdmin client.
- Reorganized API bindings into the XenAPI namespace and replaced many raw cache
  maps/references with typed objects.

### Fixed

- Fixed VM start behavior from the console, RRD NaN handling, preference colors,
  property-dialog icons, and macOS packaging.
- Added compatibility for the older FreeRDP/XRDP stack shipped by Debian 12.

[Unreleased]: https://github.com/benapetr/XenAdminQt/compare/v0.0.6-alpha...HEAD
[v0.0.6-alpha]: https://github.com/benapetr/XenAdminQt/compare/v0.0.5-alpha...v0.0.6-alpha
[v0.0.5-alpha]: https://github.com/benapetr/XenAdminQt/compare/v0.0.4-alpha...v0.0.5-alpha
[v0.0.4-alpha]: https://github.com/benapetr/XenAdminQt/compare/v0.0.3-alpha...v0.0.4-alpha
[v0.0.3-alpha]: https://github.com/benapetr/XenAdminQt/compare/v0.0.2-alpha...v0.0.3-alpha
[v0.0.2-alpha]: https://github.com/benapetr/XenAdminQt/compare/v0.0.1-alpha...v0.0.2-alpha
[v0.0.1-alpha]: https://github.com/benapetr/XenAdminQt/releases/tag/v0.0.1-alpha
