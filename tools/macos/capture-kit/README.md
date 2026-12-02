# macOS capture kit

Procedure: [`../../../docs/research/mba91/notes/README.md`](../../../docs/research/mba91/notes/README.md).

These files are not installed by the repository `install.sh`.

| File | Role |
| --- | --- |
| `install.sh` | Install the LaunchDaemon and start capture |
| `uninstall.sh` | Remove the daemon |
| `t2-aks-boot-capture.sh` | Boot marker, snapshot, and log stream |
| `com.timsonner.t2-aks-boot-capture.plist` | LaunchDaemon definition |
| `EnablePrivateLogging.mobileconfig` | Private-data profile |
| `enable-private-data-system.sh` | Fallback logging plist writer |
| `capture-en3-bridgexpc.sh` | BridgeXPC packet capture |
| `sanitize-bridgexpc-log.py` | Redact a BridgeXPC log |
| `sanitize-bridgexpc-pcap.py` | Redact a BridgeXPC pcap |
