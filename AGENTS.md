# AGENTS.md

## Before you change code

- **Task**: work comes from GitHub Issues. Read the issue and its comments first: `gh issue view <number> --comments`.
- **Domain words**: use the names in [GLOSSARY.md](GLOSSARY.md) in code, UI text and docs.
- **Decisions**: read [docs/adr/](docs/adr/) before changing security, video or what each system supports.

## Code

- **Simple first.** Use what the project already has, such as plain Make. Propose a new tool or library to the user and wait for a yes before adding it.
- **One place per fact.** A path, version or list of flags is written once and reused.
- **Same commands on both systems.** `make build` and `make run` detect the system.
- **Layers**: UI, app state, session, transport, platform. Each one calls only the layers after it. Code that differs between Linux and Windows lives in the platform layer, which also keeps `windows.h` away from `raylib.h`, because their names clash.
- **Threads**: network and video threads talk to the UI through message queues, so the UI never waits for them.

## Workflow

1. **Branch** from `main`, one per pull request: `feat/<issue>-<topic>`, for example `feat/5-device-discovery`. Bug fixes use `fix/`.
2. **Pull request**: one idea that builds and passes its tests alone. Aim for under 300 changed lines, tests included. At 400, split it.
3. **Title**: Conventional Commits, for example `feat: discover devices on the network`. The squash merge uses it as the whole commit message on `main`.
4. **Description**: what it does, what to read first, how to try it, what was checked and what was not. Start with `Part of #<issue>`; the issue's last pull request says `Closes #<issue>`.
5. **Review**: the user reviews and merges. Answer review comments with a commit and a summary in the chat, because a reply on GitHub would appear under the user's name.
6. **Issue**: tick its checklist as pull requests merge. When all of them are open, stop and wait for the user.

Run the `code-review` skill only where an issue asks for it, because it uses a lot of the user's Claude plan.

## Done means

- The app builds, runs and passes its tests on Linux and as `TARGET=windows` under Wine.
- `make lint` passes on Linux and with `TARGET=windows`, and `make sanitize` passes. Fix a finding instead of silencing it. If it is wrong, silence that one line and say why.
- The pull request says plainly what still needs a real Windows device.
- The README and docs still describe the code.
