# Catalyst Inventory Unreal plugin

`CatalystInventory` is the runtime module for the Unreal companion to
[Catalyst Inventory](https://github.com/BenjaVision-Catalyst/catalyst-inventory).
Construct an `FCIInventoryModel` from the authorized Inventory binding and
call its `AsView` with the local player's presentation context. The
description's local builder returns a `UCIInventoryView`. The scaffold
presents the immediate, visible to-one descriptions as tabs in Magritte
priority order. Each tab uses the description label and resolves its icon
through the `UCFMenuTheme` icon table. Reuse the presentation context's state
when reopening the view to restore the selected description for that Inventory.
The selected description reads the section object whose view fills the shared
panel.

For signed-in play, mount a CIInventorySessionView and bind the current local
player's Users presentation source. The session view follows User, game
profile, and Inventory, opens the Inventory through AsView, and clears it when
the source has no authorized profile. The three item sections share Foundation's
CFSpanGrid. Apparel and Gear start at six columns and Resources at four.
SetHalfSize doubles the column count while keeping each item's span.

To enable Create in both saved-set sidebars, supply the Create callback when
binding the session view. The callback sends the selected kind through the
same signed-in `UCUGameProfileSession` with `RequestProfileUpdate`. The
Inventory qualification gateway registers operation 104, with a one-byte
request of 0 for Gear Sets or 1 for Outfits. The server picks the name,
captures the equipped slots and returns an updated profile. The view uses
the section's `gearSavedSets` or `apparelSavedSets` relation to render the
list and keeps the created entry selected after the refresh.

Supply the Equip callback at the same binding to enable Equip on saved rows
in either sidebar. Send the selected row's `itemIdentifier` as the UTF-8
payload of operation 105 through `RequestProfileUpdate`. The gateway looks
up the set for the authenticated player, applies its eligible slots and
returns the updated equipment in the same profile graph.

Bind Overwrite through the same session. A one-second hold on a saved row
uses the Foundation controller button ring and sends its `itemIdentifier`
to operation 106. Overwrite uses T on keyboard and the top face button on
controllers. Releasing the input or moving to another row cancels the hold.

Bind Delete through the same session on operation 107. Hold Delete on the
keyboard or press and hold the right stick button on a controller. Delete
and Overwrite use the same one-second confirmation and cancel each other
when pressed together. After deletion, the sidebar keeps the row position
so the next saved set or Create becomes selected.

Bind Rename to enable Options on saved rows. F2 on keyboard, the left face
button on a controller, or the Options prompt opens the rename dialog for the
selected Gear Set or Outfit. Enter saves the trimmed name after validation.
The callback sends operation 108 with the saved-set UUID followed by the
UTF-8 name through the signed-in profile connection.

An independently authored Widget Blueprint can still use the named
`InventoryTile` binding and the game session's `ICFPlayerMagritteSource`
through `BindToPlayer`. Publish graph replacements and sign-out through
`OnChanged` on the game thread.

The tile reads `displayName` and either an individual item's `tierId` or a
stack's `count`. Assign icons in `ItemIcons` by Catalyst definition identifier.
Create a `CIInventoryTileTheme` Data Asset and assign it to the view's
`TileTheme` or a standalone tile's `Theme`. It controls the frame, focus
fill, backdrop blur, tier palette, text fonts, tints, minimum size and spacing. One spacing value controls the outer inset and the gaps
between the icon and visible labels. The icon preserves its aspect ratio
inside the theme's `IconSize` box.

Compact tiles and rows use the same 8-unit tier band by default. To change the
width for a presentation, assign the same `CIInventoryTierStyle` Data Asset to
each theme's `TierStyle` and edit `BandWidth` on that shared asset. The band gets
its own layout space before the tile content. Tiles with no tier, including
stacks and gadgets, use the full width for content.

Use `CIEquipmentTile` for individual tools, weapons, gear and gadgets. The
equipment row supplies `presentationKind`, an Inventory-wide
`inventoryTypeCount`, ordered `modSlots`, and offensive, defensive and utility
attribute ID lists. Each slot relates to a row with `slotIdentifier` and
optional `equippedModIdentifier`. Brand, talent and expertise are optional.
Equipment theme assets map brand and talent IDs to local art. Attribute icons
use the themed red, blue and yellow circles on tiles, rows and inspectors.
A positive numeric `storageCapacity` displays `inventoryTypeCount` as used
space over capacity, including when the used space is zero.

Use `CIWeaponToolRow` in a tool, weapon or gadget list. Bind the item with
`BindItem` and pass the list's selected item to `SetComparisonItem`.
Update the comparison item when selection changes and clear it when the
list has no selection. The widget matches numeric stats by Catalyst
identifier. Higher and lower values have distinct tints and arrows.
Equal or unavailable comparisons keep the normal value style. When the binding
supplies an inspector instead, the row displays its compact stats and uses
`inspectorConsumableIcon` for cartridge or fuel. Gadget rows use the same equipment layout with a family icon and a short
item summary. The inspector displays stats and Utility.

The row accepts the compact equipment fields plus `consumableTypeIdentifier`,
`requiredPlayerLevel`, `isProficient`, `maximumAttributes`,
`talentIdentifiers` and ordered `comparisonStats`. Each comparison stat
has a `statIdentifier`, `displayName` and numeric `value`. The server
supplies the identifiers of attributes at maximum. Create a
`CIWeaponToolRowTheme` to tune the layout and resolve the consumable,
proficiency and talent art locally.

Use `CIGearRow` for an individual gear item. It uses the same Equipment Row
layout and Inventory tier band as tool and weapon rows. `CIGearRowTheme`
resolves local brand, gear-slot, talent and junk art. The gear summary supplies
the manufacturer, optional core attribute, required player level and item
state. ARM displays the base armour from `inspectorArmour`. The core attribute
is the first icon in the attribute strip. The row can read it from the
inspector's `primary` card. The primary attribute specifies its identifier, display name, type,
numeric value, format and maximum state. Use a fractional value for
`signedPercent` (for example, 0.15 displays as +15%). Secondary attribute and
talent indicators use the shared Equipment Row rendering.

`isJunk` is a read-only state for gear presentation. The row displays that
state when supplied by the model.

The apparel grid uses `CIInventoryTile` with the category identifier, owned
count, tier and optional equipped definition identifier. Positive owned counts
appear in the top left. The view resolves equipped art by definition identifier
through `ItemIcons`. A standalone presenter can assign `Icon` after binding,
including a render target for a model preview. Empty slots use the theme's
`SlotIcons` or its default category glyph.

Use `CIResourceTile` for a stack. Bind the resource definition identifier,
optional display name and stack count. The same icon slot accepts a model
preview or resource icon. The resource theme can hide the label and supply a
fallback icon when the presenter has no definition-specific art. The Resources tab uses the shared
Inventory slide-out for a compact category rail. Press L2 or C to open or close it, and move
through the categories to focus the first stack in each group. Select a stack with Enter or the bottom face button to preview a quantity.
Up and down change the quantity, and left and right select zero or the full
stack. Use S or the top face button to split, and F2 or the left face button
to join compatible stacks. The host authorizes the transfer and publishes the
updated inventory after the projected card lands.

Use `CIApparelRow` for an individual apparel item in a list. Bind the item
summary's definition identifier, display name, tier and optional manufacturer.
The apparel row theme uses the equipment row's visual defaults with a shorter
layout. The view resolves preview art by definition identifier.

The slot picker accepts a thumbnail from the host and can use a theme glyph
when item artwork is unavailable. Equipment picker rows use their dedicated
row styles within the inventory panel bounds. Scroll the picker with the mouse
wheel or controller navigation when the choices exceed the panel height.

## Gear loadout in the editor

The optional [Catalyst Gear plugin](Gear/CatalystGear/README.md) opens and equips
owned gear through the signed-in Users editor session.

## Optional stock ACF integration

The [CatalystInventoryACF](ACF/CatalystInventoryACF) plugin belongs to Inventory. Stage it as a sibling Unreal plugin in hosts that use Ascent Combat Framework. The presentation plugin and Gear editor do not require ACF. The [stock qualification](Tests/StockACF) runs in ThatGame's isolated composition host.

* Inventory owns quantity representation, capacity checks and operations on ACF entries. Ordinary items use their authored ACF limits of 1 through 255. The twenty-entry native consumable test is a control only. ThatGame requires one inventory slot and one stack per ammunition type, even above 255. See the [single-entry reserve proof](Tests/StockACF/CIReserveProbe.cpp) for the native consumer results and remaining capacity constraints.
* For exceptional balances, author an ACF item with a maximum stack of one and an instanced UCILargeQuantityFragment. Configure its Capacity from the item definition. Each live entry has its own GUID, one fragment and an exact positive int64 quantity. The fragment is for items whose consumers understand the quantity. The host must never read the native Count as the balance or apply native count-based operations to individual units.
* AddStack, Split and Combine are authority-side C++ operations. Re-read the current entry by GUID and supply expected balances. A partial transfer preserves both identities. An exhausted source is removed by ACF. Use live-instance ACF inventory transfers for pickups. Reconstructing a pickup from class and count discards the balance.
* Gear supplies equippable definitions and uses Inventory. The host supplies project configuration, presentation and player workflows. A fragment is runtime item state. Persistent ownership and confirmed loadout changes still belong to the authenticated services. No currency or trade service is introduced here.

After ACF deserializes an inventory, call UCILargeQuantityFragment::RegisterLoadedQuantities on the server before use. Reject an invalid restoration. The stock 4.6 archive restored the GUID and amount in our test but left its fragment registration list empty. Calling ACF's public registration API through this hook twice left exactly one registration. The [dedicated server test](Tests/StockACF/CIQuantityNetwork.cpp) checks owner delivery separately. The hook assumes the current fragment layout. Import legacy Count-based saves through a versioned migration before reading them with the new item classes.

ACF reparents live fragments to the owning actor but creates client-side item instances from the FastArray entries. A default-subobject path can therefore fail to resolve. The Inventory fragment uses Unreal's dynamic subobject identity, replicates the entry GUID, and attaches itself to the matching fragment slot on the client's ACF item. It waits for OnInventoryChanged if the entry has not arrived yet. The quantity has one source on the server. The network test reads the item via GetFragmentByClass on a separate client, including a quantity-only update with no native Count change.

This is a qualification plugin. Before game deployment, prove cross-owner transfers and reconnect, reconcile saved identities and amounts, validate old saves and exercise the game UI, pickup, capacity and concurrent transaction paths. A successful local archive round trip alone cannot establish network or service persistence.

### Inventory capacity contract for stock ACF

The optional UCIReserveEquipmentComponent belongs in the ACF character's existing Equipment Component slot. Only the isolated qualification character currently selects it. Configure ReserveTypes on the component defaults with one exact ACF class per fungible reserve. Each must be weightless, stackable (descriptor greater than one), and independent of per-instance state. Bind CapacityFor to a synchronous, read-only Gear lookup for the owner and type. Unbound or nonpositive results allow no additions. Existing surplus survives a limit reduction. Inventory has no Gear formula.

| Inventory operation | Contract |
| --- | --- |
| ReserveSpace | Recompute headroom, including a free slot for the first entry. An existing entry needs no spare slot. |
| GrantReserve | Grant by opted-in type. Return the count actually admitted. |
| SpendReserve | For game-owned costs only, require the live GUID, expected balance and a positive affordable amount. Reject stale requests. |
| AdmitItem | General authority grant. Reject forced new entries for reserves. Merge through ACF and return the quantity accepted. Use this result for settlement. |
| AddToReserve | Validate the existing GUID and route through the same capacity check. |
| MoveItemsFromInventory | For reserve transfers validate the requested identity and quantity against current source storage. ACF debits the accepted count. |
| HasValidReserves | Check structural integrity after load and before exposing an inventory. Duplicate types, invalid GUIDs or nonpositive balances block admission and bulk collapse. Investigate the source before reconciliation. |

GrantReserve, AddToReserve and SpendReserve are authority-only Blueprint calls with server-side checks. They do not send a network request. Resolve the owner and validate the gameplay reason on the server before calling them. The expected count detects a changed balance, not replay after a later refill. Use transaction identities in any retryable service workflow. ACF's own consumption still enters the same component through RemoveItem. Never call SpendReserve a second time for it.

The virtual Internal_AddItem uses Super to create the native entry and ACF's protected ChangeEntry and notification hooks to extend it. Creation may expose an intermediate notification at the byte limit. Both collapse RPC overrides protect opted-in entries. Ordinary grants retain stock behaviour.

**Deployment remains blocked.** The stock non-virtual AddInventoryItemWithOptions with merging disabled and AddCountToEntry write before the HandleItemAdded hook. Direct calls through UACFInventoryComponent accepted a second entry at 2,000 and raised a separate 37-unit limit to 38. Removing the extra units afterward would lose accepted value. ACF's NumberOfItemCanTake also informs storage, crafting and swaps independently. Never offer forced insertion, generic split, direct exact-count changes or stock swap for reserves. Require pre-mutation hooks on those paths for a guarantee across unrestricted stock calls. The tests deliberately reproduce these failures on disposable inventories.

The test consumes a known pair of capacity results from the Gear fixture. Run the composition probe with -CIBaseCapacity=1600 -CIGearCapacity=2000 to replay that case. No Gear stat formula is implemented here. The test changes the supplied result at runtime and keeps existing surplus while refusing new additions. See ThatGame's stock ACF composition record for the GT calculation and measured results.

The network fixture extends the generic fragment sequence with two distinct equipped items referencing one native reserve. Run CompositionProbe before launching the server and client so the temporary host contains the data-only test actor. Shared quantity and all three GUIDs survive equipment SaveGame restore into a fresh pawn. Magazine values reset on restore. Read the shared count from the replicated inventory entry because the idle component can retain its previous total. This checks an in-memory archive and one owning client. Durable service storage and reconnect remain open.

### Trading and crafting with Gear-limited reserves

The optional ACF module uses UCIItemsManagerComponent as the controller's single replicated ACF items manager. Use UCIReserveEquipmentComponent on its pawn with the existing Gear delegate. Use UCITradeStation, a subclass of ACF's crafting and vendor component, for two-way trade. It exposes the native weight stop needed before selling into vendor storage. Sales to unqualified vendor components are refused. The supported player wallet is the equipment component itself, as stock purchases debit it directly.

On the server, validate the interaction and call SetActiveStation when opening the station. Clear it with nullptr on exit. The approval belongs to that controller and pawn. Call the usual vendor and crafting methods. No new client mutation RPC is required. Requests for a different pawn or station, stale item IDs, missing quantities and unaffordable orders stop before settlement. The server resolves the station's own recipe, checks combined demand across repeated material rows and requires full output capacity. Buying, selling, upgrades and ordinary crafting still call Super. A reduced Gear limit permits selling down surplus.

For a managed recipe output, the existing CraftItem server override uses Inventory admission instead of the parent byte-sized crafting check. GrantCraftOutput requests the complete quantity in the same entry, checks Gear again after grant notifications and removes the new amount if capacity fell. The manager rechecks payment, uses ACF RemoveCurrency and ConsumeItems, then broadcasts OnItemCrafted once. A full inventory can grow an existing stack. A new type still needs a slot. Partial pickup behaviour is unchanged.

Use UCITradeStation::CanCraftForInventory for game-owned crafting views. Bind CapacityFor to confirmed Gear data on each side. The client check is advisory. The server revalidates the station and recipe. The stock CanPawnCraftItem method remains unchanged.

Inventory blocks nested manager calls during synchronous settlement. ACF observers can see intermediate notifications. Other listeners must not mutate balances during debit. ACF has no general transaction rollback. This proof uses ACF's placeholder currency, a dedicated server and one client. It does not establish durable settlement across services.
