from pathlib import Path
root = Path(__file__).resolve().parents[2]
mk=(root/'GhosttoothAPI/Makefile').read_text()
assert 'GH5-PROBE-V19.6-20261128' in mk
assert 'GH5-V19.6-source-bundle' in mk
print('PASS V19.5 build provenance')
