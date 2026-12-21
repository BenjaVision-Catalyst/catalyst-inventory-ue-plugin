#!/usr/bin/env python3
"""Verify the committed Gear loadout in UE Editor against a leased GT Runtime."""

import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import uuid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('engine', 'project', 'library', 'identity', 'connect-reference', 'output'):
        parser.add_argument(f'--{option}', type=Path, required=True)
    parser.add_argument('--mcp-url', default='http://127.0.0.1:3001/')
    parser.add_argument('--saved-gateway-settings', type=Path,
                        help='Use the active loopback Gateway in the existing editor settings.')
    parser.add_argument('--prototype-identities', type=Path,
                        help='Directory containing the matching server credentials and sign-in.json.')
    parser.add_argument('--inventory-snapshot', type=Path,
                        help='Resume a local snapshot with --serve, or browse a read-only copy with --play-in-editor.')
    parser.add_argument('--pie-timeout', type=int, choices=(240, 480), default=240,
                        help='Allow additional time for a cold FirstPlanet editor launch.')
    parser.add_argument('--paged-inventory', action='store_true', help='Qualify FirstPlanet with 100 weapons and 150 resource stacks.')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--play-in-editor', action='store_true',
                      help='Exercise FirstPlanet’s Inventory panel in ThatGame Play-in-Editor.')
    mode.add_argument('--serve', action='store_true',
                      help='Keep a local development Runtime available for manual editor testing.')
    args = parser.parse_args()
    if args.paged_inventory and (not args.play_in_editor or args.inventory_snapshot):
        parser.error('Use --paged-inventory with --play-in-editor and the disposable seeded inventory.')
    if (args.play_in_editor or args.serve) and not args.saved_gateway_settings:
        parser.error('ThatGame and manual serving require the saved local Gateway profile.')
    if args.inventory_snapshot and (not (args.serve or args.play_in_editor) or not args.inventory_snapshot.is_file()):
        parser.error('Supply an existing snapshot with --serve or --play-in-editor.')
    if bool(args.saved_gateway_settings) != bool(args.prototype_identities):
        parser.error('Saved Gateway settings and prototype identities must be supplied together.')

    spec = importlib.util.spec_from_file_location(
        'connect_qualification', args.connect_reference / 'scripts/object-interop.py')
    connect = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(connect)

    output = args.output.resolve()
    output.mkdir(parents=True, mode=0o700)
    browse_snapshot = args.play_in_editor and args.inventory_snapshot is not None
    snapshot = output / 'inventory.ston'
    snapshot_before = None
    if browse_snapshot:
        snapshot_before = args.inventory_snapshot.read_bytes()
        snapshot.write_bytes(snapshot_before)
    elif args.inventory_snapshot:
        snapshot = args.inventory_snapshot.resolve()
    saved = args.saved_gateway_settings.resolve() if args.saved_gateway_settings else None
    settings_before = saved.read_bytes() if saved else None
    proof_file = None
    gateway_name = None
    bind = '127.0.0.1:0'
    server_name = 'localhost'
    if saved:
        configuration = json.loads(settings_before)
        gateway_name = configuration['activeGateway']
        profile = next(entry for entry in configuration['gateways'] if entry['name'] == gateway_name)
        bind, server_name = profile['address'], profile['serverName']
        host, separator, port = bind.rpartition(':')
        if host != '127.0.0.1' or not separator or not port.isdecimal() or not 0 < int(port) <= 65535:
            raise RuntimeError('Saved Gateway must have a fixed IPv4 loopback address.')
        identities = args.prototype_identities.resolve()
        proof_file = identities / 'sign-in.json'
        prototype = json.loads(proof_file.read_bytes())
        proofs = prototype['signInProofs']
        if (prototype['gatewayName'], prototype['gatewayAddress'], prototype['certificateName']) != (
                gateway_name, bind, server_name):
            raise RuntimeError('The prototype identities belong to a different saved Gateway.')
        if len(proofs) < 2 or any(not isinstance(proof, str) or not proof for proof in proofs[:2]) or proofs[0] == proofs[1]:
            raise RuntimeError('The Gateway qualification needs two distinct development proofs.')
        server = identities / 'server'
        client_certificate = Path(profile['clientCertificate'])
        client_key = Path(profile['clientKey'])
        trust = Path(profile['gatewayCertificate'])
        if trust.read_bytes() != (server / 'certificate.der').read_bytes():
            raise RuntimeError('The saved Gateway pin does not match the supplied server identity.')
        if client_certificate.read_bytes() != Path(prototype['clientCertificate']).read_bytes():
            raise RuntimeError('The saved client certificate differs from the prototype identity.')
    else:
        for role in ('server', 'editor'):
            subprocess.run([str(args.identity.resolve()), str(output / role)], check=True, stdout=subprocess.DEVNULL)
        server, editor = output / 'server', output / 'editor'
        client_certificate = editor / 'certificate.der'
        client_key = editor / 'private-key.der'
        trust = server / 'certificate.der'
    connect.write(output / 'options.json', dict(
        role='server', bind=bind, server_name=server_name, capacity=16,
        certificate=str(server / 'certificate.der'), private_key=str(server / 'private-key.der'),
        trusted_certificate=str(client_certificate),
        # A persistent editor Gateway must retire Users sessions even when
        # the editor closes without sending operation 102.
        **({'connection_events': True} if args.serve else {})))
    duration = args.pie_timeout if args.play_in_editor else 90
    stop_path = output / 'stop'
    deadline = '' if args.serve else f' or: [worker clock currentMillis - started >= {duration * 1000}]'
    enter = '' if args.serve else '[lease during: ['
    leave = ('' if args.serve else
             f"]] ensure: [CRPlatform current writeConnectEvidence: lease snapshot to: {connect.st(output / 'gt-mcp-gate.json')}]")
    name = 'CGEditorEquip' + uuid.uuid4().hex
    connect.write(output / 'owner.json', dict(globalName=name))
    quote = connect.st
    proof_source = (f"((STONJSON fromString: {quote(proof_file)} asFileReference contents) at: 'signInProofs') first: 2"
                    if proof_file else 'nil')
    seed = '{CGEditorEquipGatewayFixture starterItem'
    if args.play_in_editor:
        seed += '. CGEditorEquipGatewayFixture alternateChestItem'
    seed += '}'
    if args.play_in_editor:
        seed += ' , CGEditorEquipGatewayFixture weaponRows , { CGEditorEquipGatewayFixture modRow }'
    if args.paged_inventory:
        seed = 'CGEditorEquipGatewayFixture pagedRows'
    seed_command = '' if args.inventory_snapshot else f"inventory replaceReadRows: ({seed}) forOwner: 'editor-ada'."
    application = ('CGEditorEquipLatencyFixture' if args.play_in_editor and not browse_snapshot
                   else 'CGEditorEquipGatewayFixture')
    connect.rpc(args, output, 'dispatch', f'''| run |
run := CCNativeInteropRun new start: [
 {'' if args.serve else '| lease | lease := CCNativeMcpLease forRunningServers.'}
 {enter}
 | configuration inventoryConfiguration worker inventory service watch started announced persisted |
 configuration := CCQuicConfiguration new
   nativeOptionsJson: {quote(output / 'options.json')} asFileReference contents;
   libraryPath: {quote(args.library.resolve())};
   nativeProtocolVersion: 2;
   allowedOperations: (#(101 102 103), CGInventoryGateway operations);
   bindings: {{CRServiceBindingConfiguration new
     identifier: #inventory; serviceIdentifier: #inventory; yourself}};
   principal: 'editor-test';
   applicationClass: {application};
   yourself.
 worker := CRPlatform current newLocalWorker.
 (worker respondsTo: #configureIdentifier:hostIdentifier:)
   ifTrue: [worker configureIdentifier: #editorEquip hostIdentifier: #editorEquip]
   ifFalse: [worker workerHandle workerIdentifier: #editorEquip].
 worker bindRuntime: CRRuntime new hostIdentifier: #editorEquip.
 worker applyFailureEvidenceConfiguration: (CRFailureEvidenceConfiguration new ringBufferCapacity: 8; yourself) version: 1.
 inventoryConfiguration := CIInventoryConfiguration new
   identifier: #inventory;
   serviceClass: CGInventoryService;
   authoritative: true;
   inventorySnapshotPath: {quote(snapshot)};
   yourself.
 inventory := worker services installServiceClass: CGInventoryService
   serviceIdentifier: #inventory configuration: inventoryConfiguration.
 CGEditorEquipGatewayFixture useInventory: inventory; useProofs: ({proof_source}).
 service := worker services installServiceClass: CCQuicService serviceIdentifier: #connect configuration: configuration.
 started := worker clock currentMillis.
 announced := false.
 watch := CRRepeatingSchedule workUnitFactory: [
   | statistics |
   statistics := service status at: #statistics.
   (announced not and: [(statistics at: #nativePhase) = 1]) ifTrue: [
    {seed_command}
    CRPlatform current writeConnectEvidence: (Dictionary new at: 'port' put: (statistics at: #port); yourself)
      to: {quote(output / 'ready.json')}.
    announced := true].
   ((CRPlatform current connectFileExists: {quote(stop_path)}){deadline})
     ifTrue: [CRStopWorker new] ifFalse: [CRIdleWorkUnit new]]
  key: #editorEquip intervalMillis: 2 scheduledMillis: started.
 worker scheduler addRuntimeSchedule: watch.
 [worker start] ensure: [
   worker status = CRStatus stopped ifFalse: [
     worker stop.
     [worker stopAndUninstallServices] whileFalse: [
       worker isWorkQueueEmpty ifFalse: [worker runNextWorkCycle].
       CRPlatform current sleepMilliseconds: 1]].
   worker scheduler removeSchedule: watch.
   CGEditorEquipGatewayFixture useInventory: nil; useProofs: nil].
 persisted := (CIInventorySnapshotStore at: {quote(snapshot)})
   allRowsForOwner: 'editor-ada'.
 CRPlatform current writeConnectEvidence: (Dictionary new
   at: 'workerStopped' put: worker status = CRStatus stopped;
   at: 'loadedWeapons' put: ((persisted select: [ :row |
    (row isKindOf: CIInventoryEquipmentSummary) and: [row presentationKind = 'weapon' and: [row isEquippedEquipment]] ])
     collect: [ :row | {{row itemIdentifier. row equippedSlotIdentifier}} ]);
   at: 'savedGearSets' put: (((CIInventorySnapshotStore at: {quote(snapshot)}) savedSetsForOwner: 'editor-ada') at: 'gear' ifAbsent: [#()]) size;
   at: 'loadedItem' put: (persisted ifEmpty: [nil] ifNotEmpty: [:rows | rows first itemIdentifier]);
   at: 'loadedSlot' put: (persisted ifEmpty: [nil] ifNotEmpty: [:rows | rows first equippedSlotIdentifier]);
   at: 'queueEmpty' put: worker isWorkQueueEmpty;
   at: 'buffersReleased' put: (service status at: #buffersReleased);
   at: 'service' put: service status;
   at: 'failures' put: (worker workerHandle failedWorkUnitExecutions asArray collect: [:failure | failure errorMessage]);
   yourself) to: {quote(output / 'evidence.json')}.
 {leave}].
Smalltalk globals at: {quote(name)} asSymbol put: run. run snapshot''')
    try:
        ready = connect.wait_json(output / 'ready.json', timeout=20)
        fixture = output / 'fixture.json'
        address = f'127.0.0.1:{ready["port"]}'
        if saved and address != bind:
            raise RuntimeError('The qualification Gateway opened a different address.')
        if args.serve:
            print(f'{gateway_name} is ready at {address}. Stop file: {stop_path}', flush=True)
            import time
            while not stop_path.exists() and not (output / 'evidence.json').exists():
                time.sleep(.5)
            return
        connect.write(fixture, dict(
            address=address, certificate=str(client_certificate), key=str(client_key), trust=str(trust),
            browseSavedInventory=browse_snapshot, pagedInventory=args.paged_inventory,
            **(dict(gatewayName=gateway_name, existingProofFile=str(proof_file)) if saved else {})))
        executable = args.engine.resolve() / 'Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor'
        report = output / 'report'
        report.mkdir()
        test_name = 'ThatGame.Inventory.ActiveGateway' if args.play_in_editor else 'Catalyst.Gear.Editor.Equip'
        fixture_argument = 'TGCInventoryGatewayFixture' if args.play_in_editor else 'CGEquipFixture'
        rendering = (['-TGCLegacyInventory'] if args.play_in_editor and not args.paged_inventory else []) if args.play_in_editor else ['-nullrhi']
        command = [str(executable), str(args.project.resolve()), '-unattended', '-nop4', *rendering, '-nosound',
                   '-nosplash', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
                   f'-ExecCmds=Automation RunTests {test_name}',
                   f'-ReportExportPath={report}', f'-abslog={report / "editor.log"}',
                   f'-CCGatewaySettings={saved or output / "gateways.json"}', f'-{fixture_argument}={fixture}']
        with (report / 'console.log').open('w') as log:
            subprocess.run(command, check=True, timeout=duration - 5, stdout=log, stderr=subprocess.STDOUT)
        tests = json.loads((report / 'index.json').read_text(encoding='utf-8-sig'))['tests']
        if len(tests) != 1 or tests[0]['state'] != 'Success':
            raise RuntimeError(f'UE Gear equip failed. See {report}')
    finally:
        stop_path.touch()
        if args.serve:
            evidence = connect.wait_json(output / 'evidence.json')
            connect.rpc(args, output, 'join', f'''
| run |
run := Smalltalk globals at: {quote(name)} asSymbol.
run waitForMillis: 1000.
self assert: run isFinished.
Smalltalk globals removeKey: {quote(name)} asSymbol.
run snapshot''')
        else:
            evidence = connect.finish_gt(args, output)
    if not all(evidence[key] for key in ('workerStopped', 'queueEmpty', 'buffersReleased')) or evidence['failures']:
        raise RuntimeError(f'Gear Runtime did not complete cleanly: {evidence}')
    if browse_snapshot:
        if snapshot.read_bytes() != snapshot_before or args.inventory_snapshot.read_bytes() != snapshot_before:
            raise RuntimeError('Browsing Inventory changed the saved snapshot.')
    elif args.paged_inventory:
        if ['paged-weapon-090', 'MeleeWeapon'] not in evidence['loadedWeapons']:
            raise RuntimeError('The paged equip did not survive snapshot reload.')
    elif (evidence['loadedItem'], evidence['loadedSlot']) != ('pointman-owned-1', 'Chest'):
        raise RuntimeError(f'Snapshot reload did not show the committed Pointman equip: {evidence}')
    if args.play_in_editor and not (browse_snapshot or args.paged_inventory):
        if sorted(evidence['loadedWeapons']) != [['primary-owned-1', 'MeleeWeapon'], ['sidearm-owned-1', 'RangedWeapon']]:
            raise RuntimeError('The committed primary weapon and sidearm were missing after snapshot reload.')
        if evidence['savedGearSets']:
            raise RuntimeError('The deleted Gear Set remained in the saved Inventory snapshot.')
    if saved and saved.read_bytes() != settings_before:
        raise RuntimeError('The editor changed the saved Gateway profile during qualification.')
    print(f'Passed {tests[0]["fullTestPath"]}. Evidence: {output}')


if __name__ == '__main__':
    main()
