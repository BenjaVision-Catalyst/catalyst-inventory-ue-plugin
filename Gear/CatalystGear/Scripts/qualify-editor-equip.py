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
    args = parser.parse_args()

    spec = importlib.util.spec_from_file_location(
        'connect_qualification', args.connect_reference / 'scripts/object-interop.py')
    connect = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(connect)

    output = args.output.resolve()
    output.mkdir(parents=True, mode=0o700)
    for role in ('server', 'editor'):
        subprocess.run([str(args.identity.resolve()), str(output / role)], check=True, stdout=subprocess.DEVNULL)
    server, editor = output / 'server', output / 'editor'
    connect.write(output / 'options.json', dict(
        role='server', bind='127.0.0.1:0', server_name='localhost', capacity=16,
        certificate=str(server / 'certificate.der'), private_key=str(server / 'private-key.der'),
        trusted_certificate=str(editor / 'certificate.der')))
    name = 'CGEditorEquip' + uuid.uuid4().hex
    connect.write(output / 'owner.json', dict(globalName=name))
    quote = connect.st
    connect.rpc(args, output, 'dispatch', f'''| run |
run := CCNativeInteropRun new start: [ | lease |
 lease := CCNativeMcpLease forRunningServers.
 [lease during: [
 | configuration inventoryConfiguration worker inventory service watch started announced persisted |
 configuration := CCQuicConfiguration new
   nativeOptionsJson: {quote(output / 'options.json')} asFileReference contents;
   libraryPath: {quote(args.library.resolve())};
   nativeProtocolVersion: 2;
   allowedOperations: (#(101 102), CGInventoryGateway operations);
   bindings: {{CRServiceBindingConfiguration new
     identifier: #inventory; serviceIdentifier: #inventory; yourself}};
   principal: 'editor-test';
   applicationClass: CGEditorEquipGatewayFixture;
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
   inventorySnapshotPath: {quote(output / 'inventory.ston')};
   yourself.
 inventory := worker services installServiceClass: CGInventoryService
   serviceIdentifier: #inventory configuration: inventoryConfiguration.
 CGEditorEquipGatewayFixture useInventory: inventory.
 service := worker services installServiceClass: CCQuicService serviceIdentifier: #connect configuration: configuration.
 started := worker clock currentMillis.
 announced := false.
 watch := CRRepeatingSchedule workUnitFactory: [
   | statistics |
   statistics := service status at: #statistics.
   (announced not and: [(statistics at: #nativePhase) = 1]) ifTrue: [
    inventory replaceReadRows: {{CGEditorEquipGatewayFixture starterItem}} forOwner: 'editor-ada'.
    CRPlatform current writeConnectEvidence: (Dictionary new at: 'port' put: (statistics at: #port); yourself)
      to: {quote(output / 'ready.json')}.
    announced := true].
   ((CRPlatform current connectFileExists: {quote(output / 'stop')})
    or: [worker clock currentMillis - started >= 90000])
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
   CGEditorEquipGatewayFixture useInventory: nil].
 persisted := (CIInventorySnapshotStore at: {quote(output / 'inventory.ston')})
   allRowsForOwner: 'editor-ada'.
 CRPlatform current writeConnectEvidence: (Dictionary new
   at: 'workerStopped' put: worker status = CRStatus stopped;
   at: 'loadedItem' put: (persisted ifEmpty: [nil] ifNotEmpty: [:rows | rows first itemIdentifier]);
   at: 'loadedSlot' put: (persisted ifEmpty: [nil] ifNotEmpty: [:rows | rows first equippedSlotIdentifier]);
   at: 'queueEmpty' put: worker isWorkQueueEmpty;
   at: 'buffersReleased' put: (service status at: #buffersReleased);
   at: 'service' put: service status;
   at: 'failures' put: (worker workerHandle failedWorkUnitExecutions asArray collect: [:failure | failure errorMessage]);
   yourself) to: {quote(output / 'evidence.json')}.
 ]] ensure: [CRPlatform current writeConnectEvidence: lease snapshot to: {quote(output / 'gt-mcp-gate.json')}]].
Smalltalk globals at: {quote(name)} asSymbol put: run. run snapshot''')
    try:
        ready = connect.wait_json(output / 'ready.json', timeout=20)
        fixture = output / 'fixture.json'
        connect.write(fixture, dict(
            address=f'127.0.0.1:{ready["port"]}', certificate=str(editor / 'certificate.der'),
            key=str(editor / 'private-key.der'), trust=str(server / 'certificate.der')))
        executable = args.engine.resolve() / 'Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor'
        report = output / 'report'
        report.mkdir()
        command = [str(executable), str(args.project.resolve()), '-unattended', '-nop4', '-nullrhi', '-nosound',
                   '-nosplash', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
                   '-ExecCmds=Automation RunTests Catalyst.Gear.Editor.Equip',
                   f'-ReportExportPath={report}', f'-abslog={report / "editor.log"}',
                   f'-CCGatewaySettings={output / "gateways.json"}', f'-CGEquipFixture={fixture}']
        with (report / 'console.log').open('w') as log:
            subprocess.run(command, check=True, timeout=85, stdout=log, stderr=subprocess.STDOUT)
        tests = json.loads((report / 'index.json').read_text(encoding='utf-8-sig'))['tests']
        if len(tests) != 1 or tests[0]['state'] != 'Success':
            raise RuntimeError(f'UE Gear equip failed. See {report}')
    finally:
        (output / 'stop').touch()
        evidence = connect.finish_gt(args, output)
        if not all(evidence[key] for key in ('workerStopped', 'queueEmpty', 'buffersReleased')) or evidence['failures']:
            raise RuntimeError(f'Gear Runtime did not complete cleanly: {evidence}')
        if (evidence['loadedItem'], evidence['loadedSlot']) != ('pointman-owned-1', 'Chest'):
            raise RuntimeError(f'Snapshot reload did not show the committed Pointman equip: {evidence}')
    print(f'Passed {tests[0]["fullTestPath"]}. Evidence: {output}')


if __name__ == '__main__':
    main()
