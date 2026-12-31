"""Construct a scratch-only test build source; never edit a real checkout."""
from pathlib import Path
import sys
root=Path(sys.argv[1]).resolve()
if not str(root).startswith("/tmp/pa-pad-source."):
    raise SystemExit("Copy source into /tmp/pa-pad-source.* first")
source=root/"sway/server.c"
fixture=(root/"tests/tablet/pa_pad_fixture.inc").read_text()
s=source.read_text()
if "install_test_pad" in s:raise SystemExit("already injected")
a=s.index("bool server_start(struct sway_server *server)")
s=s[:a]+fixture+"\n"+s[a:]
b=s.index("\n\treturn true;\n}",s.index("bool server_start("))
source.write_text(s[:b]+"\n\tinstall_test_pad(server);\n"+s[b:])
