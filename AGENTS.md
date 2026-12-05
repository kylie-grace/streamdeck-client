# Freenove development guidance

Read FREENOVE_PLATFORM.md, README.md and this component's build, dependency and test documentation. Preserve upstream history and source/third-party notices.

Keep private settings, credentials, pairing state and backups out of Git. Build only a measured raw app for managed installation; never overwrite another app, store, bootloader or table with a standalone factory bundle. Source, host tests, compile, readback and physical qualification are separate.

Use explicit approved development/cache/temp paths. In the maintainer's private workspace, also follow its coordinating AGENTS/AUTHORIZATION files. External contributors should use suitable local paths, not assume that private workstation paths exist.

Keep display/network/touch work on the single Arduino loop thread. Retain the exact reviewed sibling WebSockets pin.
