# Factory Outpost 0.11.4 history

This branch preserves local development snapshots imported during storage cleanup. Its tip uses the code and assets from [the standalone checkpoint](https://github.com/darylbwickham-design/FactoryOutpost/tree/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180). Use the [development branch](https://github.com/darylbwickham-design/FactoryOutpost/tree/development-0.11.4) for current work. The archive adds historical reports and diagnostic source outside the plugin source folder. The earlier checkpoints predate the standalone repair.

## Restore an earlier source tree

Choose a snapshot below. Download that commit’s source or check it out separately. With Python 3.11 or newer, run **python BuildAssets/restore_lance.py** from the module root. That reconstructs Content/Lance.bin from eight tracked pieces and checks the digest before replacing a missing rig. The parts were checked against the original binary in both source ZIPs. The expected SHA-256 is fa4fb468eabf1bacdf69ba072d50e7241382ab8fbaf0316360123deac07a210c.

The links preserve the original code and assets as Git files. The ZIP hashes identify the original inputs. The ZIP containers, redundant assembled rig, and personal references in audit prose were omitted. The import commits use the actual import date.

| Original source archive | Git snapshot | Tracked files | Original ZIP SHA-256 |
|---|---|---:|---|
| FactoryOutpost-source-0.11.4-dev.zip | [b3586e5d01](https://github.com/darylbwickham-design/FactoryOutpost/tree/b3586e5d0132a8a9199862af11fd5bf8e7c616c1) | 151 | 029e378069729817713be1a14baab514608ca97b690e64a81c8db3a4bef3ee67 |
| FactoryOutpost-source-0.11.4-dev-api1.1.zip | [a344355c50](https://github.com/darylbwickham-design/FactoryOutpost/tree/a344355c50429b489118a8069e81bbd85404d97a) | 162 | 58182cd6d789b5f3813f057ec7a57cdcb5d310dfe814c860b4f34aa1aebeb125 |

## Test history

- [Original audit](../OUTPOST-AUDIT.md), [integration handoff](../OUTPOST-INTEGRATION.md) and [wiki review](../OUTPOST-WIKI-AUDIT.md).
- [Initial build checks](../OUTPOST-VERIFICATION.md), [isolated game trials](../OUTPOST-GAME-TESTS.md) and [gift clearance regression](../OUTPOST-RIFT-REGRESSION.md). These runs included Factory Parts.
- [Standalone editor checks](FoundryLab/Editor/RESULTS.md), [standalone shipping and consumer tests](../OUTPOST-STANDALONE-TESTS.md) and [candidate checksums](Checksums.md). Two unmodified standalone sessions timed out offline. The gameplay results required the desktop hardware response described in the test report.
- [Editor probe changes](Editor), [runtime probes](Probes), [FoundryLab test sources](FoundryLab) and [historical test utilities](TestTools). These are records of separate experiments. They are excluded from the shipped plugin. The historical harnesses expect retired paths and fixtures. Local paths have been removed or replaced. Test plugin descriptors use a .txt suffix to prevent discovery.

Historical notes describe the evidence available at the time. Local QA links are retained as descriptions. Temporary logs, profiles, machine-specific outputs, test saves, generated intermediates, game installations, engine files, vendor SDKs, and packaged binaries are excluded. No test installation is required to read this archive.
