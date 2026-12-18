# Catalyst Gear for the Unreal Editor

Install this directory as its own plugin alongside Catalyst Inventory, Users,
and Connect. Select a ready Gateway in Connect and sign in through
**Window → Catalyst Users**. In **Window → Catalyst Gear**, open the gear
inventory and select an unequipped owned item. The equipped list refreshes from
the result returned by the Gear-backed Inventory service. Signing out hides
the previous loadout, including when a new Users session reuses the Gateway.

The Gateway routes Inventory and Gear requests for the subject verified by Users.
Gear operations 109 and 110 read and equip wearable gear. Operation 111 equips
an owned wearable or weapon in a compatible slot and returns the committed
Inventory profile in the same reply.
The request carries the observed subject, target slot, and owned item ID. Gear
checks these against the verified subject and the authoritative Inventory.

`Scripts/qualify-editor-equip.py` starts the isolated Runtime using the Inventory
`ConnectTests` group. It exercises editor sign-in, the Gear tab, equip, reopen,
and a user switch. After teardown it checks the saved Inventory snapshot.

For an existing local Prototype Gateway, supply `--saved-gateway-settings` with
the editor's settings file and `--prototype-identities` with the matching
development identities directory. The qualification reuses the active profile's
address and certificate pin. It reads the development proofs from `sign-in.json`
and runs a disposable Gear Inventory snapshot with one owned Pointman.

Use `--play-in-editor` with the ThatGame project to qualify its actual
FirstPlanet Inventory view. The selected item appears as soon as the player
confirms a slot choice. Successful replies keep the displayed loadout steady.
A rejected choice restores the committed slot and alerts the player. The test
delays equip replies and rejects a weapon move to cover both outcomes.
Gear projects the saved item instance into the existing Inventory tile and
inspector. The qualification checks rolled attributes, talent text, weapon
stats and mod storage alongside the equip flow.

Use `--serve` with the same saved profile and development identities to keep the local Prototype
Gateway available for manual editor play. Create the printed stop file to stop
that development Runtime.

Persistent serving requires the Connect transport and GT service with
connection retirement support. The controller enables `connection_events`
on the server. When an editor disconnects, Connect delivers its connection ID
to Users after the connection's admitted requests finish. Users removes that
session even if the editor never sent sign-out. Use matching native and GT
revisions when starting the server.

To resume an existing development Inventory with `--serve`, pass its snapshot
using `--inventory-snapshot`. With that option the service loads the existing
items and saved sets. FirstPlanet qualification uses a separate snapshot.

Use `--play-in-editor --inventory-snapshot <path>` to open Inventory against a
copy of a saved loadout. This checks the full profile in FirstPlanet and
verifies that browsing preserves the snapshot.

Use `--play-in-editor --paged-inventory` to exercise demand-loaded Gear
choices and Resources in FirstPlanet. The disposable fixture includes 100
weapons and 150 stacks. It tests late items, inspectors, cached reopen,
and optimistic equip through the original controls.
