"""Offline asset check; does not compile or communicate with a device."""
from pathlib import Path
import gzip
import re
import unittest
import importlib.util
import tempfile

ROOT=Path(__file__).resolve().parents[1]
HEADER=ROOT/"src/infrastructure/network/portal_html.h"
SOURCE=ROOT/"tools/portal.html"


def unpack_header(path):
    text=path.read_text(encoding="utf-8")
    body=text.split("PORTAL_HTML_GZ[] PROGMEM = {",1)[1].split("};",1)[0]
    data=bytes(int(x,16) for x in re.findall(r"0x([0-9A-Fa-f]{2})",body))
    size=int(re.search(r"PORTAL_HTML_GZ_LEN = (\d+)",text).group(1))
    if len(data)!=size:
        raise ValueError("gzip array length differs from declaration")
    return data,gzip.decompress(data)


class CaptivePortalAsset(unittest.TestCase):
    def test_committed_header_matches_source(self):
        _,decoded=unpack_header(HEADER)
        self.assertEqual(decoded,SOURCE.read_text(encoding="utf-8").encode("utf-8"))

    def test_real_generator_roundtrip_and_repeatability(self):
        spec=importlib.util.spec_from_file_location("generator",ROOT/"tools/generate_portal_html_h.py")
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as directory:
            module.OUT_HEADER=Path(directory)/"portal_html.h"
            module.main()
            data,decoded=unpack_header(module.OUT_HEADER)
            self.assertEqual(decoded,SOURCE.read_text(encoding="utf-8").encode("utf-8"))
            module.main()
            second,_=unpack_header(module.OUT_HEADER)
            self.assertEqual(data,second)

if __name__=="__main__":
    unittest.main()
