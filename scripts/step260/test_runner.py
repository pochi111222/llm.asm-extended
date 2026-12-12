import sys, tempfile, unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import integration_v180 as r
class TestRunner(unittest.TestCase):
    def setUp(self):
        self.t=tempfile.TemporaryDirectory(); self.addCleanup(self.t.cleanup); self.s=Path(self.t.name)
    def build_fixture(self):
        out=self.s/'iso'; out.mkdir(); gates={}
        for n,(_,_,_,suffix) in r.VARIANTS.items():
            p=out/(r.ISO+suffix+'.iso'); p.write_bytes(n.encode()); sha=r.sha(p)
            r.dump(p.with_suffix('.verified.json'),{'iso_sha256':sha}); gates[n]={'name':p.name,'sha256':sha}
        r.dump(self.s/'build.json',{'gates':gates,'host260':'PASS','host259':'PASS','objects':'PASS'})
    def test_build_missing(self):
        with self.assertRaisesRegex(RuntimeError,'Build gate'):r.check_build(self.s)
    def test_build_tamper(self):
        self.build_fixture(); r.check_build(self.s)
        (self.s/'iso'/(r.ISO+'.iso')).write_bytes(b'wrong')
        with self.assertRaisesRegex(RuntimeError,'hash mismatch'):r.check_build(self.s)
    def test_build_wrong_report(self):
        self.build_fixture(); r.dump(self.s/'iso'/(r.ISO+'.verified.json'),{'iso_sha256':'bad'})
        with self.assertRaisesRegex(RuntimeError,'hash mismatch'):r.check_build(self.s)
    def test_prepare_gate(self):
        with patch.object(r,'download') as dl:
            with self.assertRaisesRegex(RuntimeError,'Run metadata first'):r.prepare(self.s)
            dl.assert_not_called()
    def test_publish_no_overwrite(self):
        self.build_fixture(); r.dump(self.s/'prepared.json',{'config_sha256':'unused'});r.dump(self.s/'disk.json',{'vmdk_sha256':'unused'})
        d=self.s/'existing';d.mkdir()
        with self.assertRaisesRegex(RuntimeError,'Destination exists'):r.publish(self.s,d)
    def test_publish_checked(self):
        self.build_fixture(); a=self.s/'gemma4b.vmdk';a.write_bytes(b'fake disk'); b=self.s/'config-v180-step260.vmdk';b.write_bytes(b'fake config')
        r.dump(self.s/'prepared.json',{'config_sha256':r.sha(b)});r.dump(self.s/'disk.json',{'vmdk_sha256':r.sha(a)})
        d=self.s/'new';
        with patch.object(r.shutil,'disk_usage',return_value=type('D',(),{'free':100*r.GIB})()):r.publish(self.s,d)
        m=r.read(d/'SHA256.json');self.assertEqual(len(m),6)
        for n,h in m.items():self.assertEqual(r.sha(d/n),h)
    def test_hash_stream(self):
        import hashlib
        p=self.s/'sample';b=bytes(range(256))*10000;p.write_bytes(b);self.assertEqual(r.sha(p),hashlib.sha256(b).hexdigest())
if __name__=='__main__':unittest.main(verbosity=2)
