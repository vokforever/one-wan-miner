HiveOS packaging layout for qubitcoin miner (version 0.0.5)

This directory mirrors a typical miner layout in HiveOS:
- /hive/miners/qubitcoin
  - h-config.sh
  - h-manifest.conf
  - h-run.sh
  - h-stats.sh
  - /0.0.5
    - qubitcoin-miner-linux.tar.gz  (to be placed here during packaging)
    - bin/ (created on the rig by h-run.sh after extraction)

What to do next (release steps):
1) Place the Linux payload into the version folder:
   Copy artifacts/qubitcoin-miner-linux.tar.gz to hiveos/qubitcoin/0.0.5/qubitcoin-miner-linux.tar.gz

2) Create a distributable tarball for HiveOS custom miner:
   From repository root:
     tar -czf qubitcoin-hiveos-0.0.5.tar.gz -C hiveos/qubitcoin .

   This archive should contain:
     ./h-config.sh
     ./h-manifest.conf
     ./h-run.sh
     ./h-stats.sh
     ./0.0.5/qubitcoin-miner-linux.tar.gz

3) On a HiveOS rig, install by copying to /hive/miners/qubitcoin and extracting:
   mkdir -p /hive/miners/qubitcoin
   tar -xzf qubitcoin-hiveos-0.0.5.tar.gz -C /hive/miners/qubitcoin
   chmod +x /hive/miners/qubitcoin/h-*.sh

4) Configure in HiveOS Web UI:
   Miner: Custom
   Miner name: qubitcoin
   Version: 0.0.5
   Wallet / Worker / Pool URL: as needed (mapped by h-config.sh)
   Optional: CUSTOM_ARGS for additional flags
   Start miner.

Notes:
- h-run.sh extracts payload to /hive/miners/qubitcoin/0.0.5/bin and launches the binary.
- h-stats.sh queries http://127.0.0.1:4058/stats if your miner API exposes stats on that port.
- If GLIBC or CUDA runtime dependencies are not available on the rig, consider adding a ./lib directory into 0.0.5 and setting LD_LIBRARY_PATH in h-config.sh (already prepared).