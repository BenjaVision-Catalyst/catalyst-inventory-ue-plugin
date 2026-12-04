# Catalyst Gear for the Unreal Editor

Install this directory as its own plugin alongside Catalyst Inventory, Users,
and Connect. Select a ready Gateway in Connect and sign in through
**Window → Catalyst Users**. In **Window → Catalyst Gear**, open the gear
inventory and select an unequipped owned item. The equipped list refreshes from
the result returned by the Gear-backed Inventory service. Signing out hides
the previous loadout, including when a new Users session reuses the Gateway.

The Gateway allowlist includes Users operations 101 and 102 and Gear operations
109 and 110. Its authenticated application delegates 109 and 110 to
`CGInventoryGateway` against the configured `CGInventoryService`. Gear receives
the already verified subject. The equip intent includes the observed Users subject
and owned item ID. The service requires that subject to match the identity verified
by Users before checking the item.

`Scripts/qualify-editor-equip.py` starts the isolated Runtime using the Inventory
`ConnectTests` group. It exercises editor sign-in, the Gear tab, equip, reopen,
and a user switch. After teardown it checks the saved Inventory snapshot.

For an existing local Prototype Gateway, supply `--saved-gateway-settings` with
the editor's settings file and `--prototype-identities` with the matching
development identities directory. The qualification reuses the active profile's
address and certificate pin. It reads the development proofs from `sign-in.json`
and runs a disposable Gear Inventory snapshot with one owned Pointman.

Use `--play-in-editor` with the ThatGame project to qualify its actual
FirstPlanet Inventory view and the wearable equip path. Use `--serve` with the
same saved profile and development identities to keep the local Prototype
Gateway available for manual editor play. Create the printed stop file to stop
that development Runtime.

To resume an existing development Inventory with `--serve`, pass its snapshot
using `--inventory-snapshot`. With that option the service loads the existing
items and saved sets. FirstPlanet qualification uses a separate snapshot.
