import unittest
from check_step258_net import verify_network_log

class NetEvidence(unittest.TestCase):
    good = '\n'.join(['[fw-net] final map stage: 0x0000000000000007', '[net] firmware handoff verified; UC MMIO admitted', '[net] NIC admitted; acquiring address','[net] IPv4 192.168.56.42 port 8080'])
    def test_admitted(self):
        self.assertTrue(verify_network_log(self.good)[0])
    def test_missing_or_invalid(self):
        for line in self.good.splitlines():
            self.assertFalse(verify_network_log(self.good.replace(line,''))[0])
        self.assertFalse(verify_network_log(self.good.replace('192.168.56.42','0.0.0.0'))[0])
        self.assertFalse(verify_network_log(self.good.replace('8080','65536'))[0])
    def test_fail_after_success(self):
        for bad in ('[net] stopped; serial remains available','[net] admission failed: firmware NIC handoff; serial only','[net] NIC unavailable; serial remains available','[fw-net] changed at ExitBootServices; reject NIC','[FATAL] test'):
            self.assertFalse(verify_network_log(self.good+'\n'+bad)[0])
if __name__=='__main__': unittest.main(verbosity=2)
