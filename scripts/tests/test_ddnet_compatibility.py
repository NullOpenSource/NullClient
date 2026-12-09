import importlib.util
from pathlib import Path
import unittest
spec=importlib.util.spec_from_file_location("compat",Path(__file__).resolve().parents[1]/"check_ddnet_compatibility.py")
compat=importlib.util.module_from_spec(spec);spec.loader.exec_module(compat)
class CompatibilityTests(unittest.TestCase):
 def test_actual_header_and_newer_release(self):
  local=compat.fields((compat.ROOT/"src/game/version.h").read_text(encoding="utf-8"))
  upstream=dict(local,DDNET_VERSION_NUMBER=str(int(local["DDNET_VERSION_NUMBER"])+10))
  report=compat.compare(local,upstream)
  self.assertTrue(report["newer_upstream"])
  self.assertTrue(report["protocol_identifiers_match"])
  self.assertFalse(report["official_client_attestation"])
 def test_protocol_difference_is_reported(self):
  local=compat.fields((compat.ROOT/"src/game/version.h").read_text(encoding="utf-8"))
  self.assertFalse(compat.compare(local,dict(local,GAME_NETVERSION="changed"))["protocol_identifiers_match"])
 def test_missing_fields_are_not_silently_accepted(self):
  with self.assertRaises(ValueError):compat.fields('#define GAME_NAME "DDNet"')
if __name__=="__main__":unittest.main()
