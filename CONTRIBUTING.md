# Contributing

Thanks for helping. The most useful help now is a report from a machine
the plugin has not seen: see [docs/reporting.md](docs/reporting.md).
Issues and pull requests are welcome.

## Before you start

- Read [AGENTS.md](AGENTS.md) for the rules that always apply (they are
  for people too).
- For anything larger than a fix, open an issue first so we can agree on
  the approach. The design is in [docs/design.md](docs/design.md).

## Making a change

```sh
make test         # unit tests; the PHP tests need Docker
make workbench    # after a change to tools/gen-workbench.py
make docker-deb   # build the .deb in Docker (any OS)
```

- The helper only reads: it never changes hardware, never loads a driver
  and never sends a command to a disk.
- Every RPC method is for administrators only. Names from hardware and
  firmware are shown only in `text` cells.
- A new machine gets a fixture in `tests/fixtures/`, recorded with
  `hardwareinfo record` and checked for private data.
- Versions are PEP 440: `8.0.N`.
- Title the pull request as a [conventional commit](https://www.conventionalcommits.org)
  (`feat: ...`, `fix: ...`, `docs: ...`, `chore: ...`, with an optional
  scope). It is squash-merged under that title, and release-please makes
  the version and the release notes from it, so write `feat` and `fix`
  titles for the NAS owner. CI checks the title.
- `main` is protected: every change reaches it through a pull request,
  and CI must pass first. Pull requests are squashed.
- Don't include host names, IP addresses, serials or MAC addresses in
  issues, commits or fixtures.
