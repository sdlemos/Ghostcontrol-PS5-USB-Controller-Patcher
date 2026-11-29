from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[2]
sources = root / "core/src/bt"
test = root / "core/tests/bluetooth/test_usb_event_transfer.c"
adapter = (sources / "hci_usb.c").read_text()
assert "xfer_open(c, c->n_event, c->ep_events, HCI_EVENT_MAX)" in adapter
assert "xfer_start(c, i, HCI_EVENT_MAX)" in adapter
with tempfile.TemporaryDirectory(prefix="gc-hci-transfer-") as tmp:
    binary = Path(tmp) / "test-hci-transfer"
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(sources),
        str(test), str(sources / "hci_rx.c"),
        "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], cwd=tmp, check=True)
print("PASS complete and truncated HCI event transfers")
