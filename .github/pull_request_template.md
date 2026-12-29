## What and why

<!-- What does this change, and what problem does it solve? -->

## Tested on

<!-- "Unit tests only", or the machine, OMV version and the pages you
checked. Leave out host names, IP addresses, serials and MAC addresses. -->

## Checklist

- [ ] The title is a conventional commit (`feat:`, `fix:`, `docs:`, ...);
      `feat` and `fix` titles are the release notes
- [ ] `make test` passes
- [ ] Every new RPC method checks for the administrator role
- [ ] Every table column names a cell template; names from hardware only in `text` cells
- [ ] The helper still only reads: no driver loaded, no disk woken, no `smartctl` or `hdparm`
- [ ] Workbench YAML changed in `tools/gen-workbench.py` and regenerated with `make workbench`
- [ ] New fixtures were recorded with `hardwareinfo record` and checked for private data
- [ ] AI assistance, if any, is named in an `Assisted-by:` trailer
