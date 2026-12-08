"""Serial evidence of RC2 NIC handoff and IPv4 admission, not packet correctness."""
import re
import ipaddress

def verify_network_log(text):
    if re.search(r'\[net\] (admission failed|stopped|NIC unavailable)|\[fw-net\] changed at ExitBootServices|\[(FAIL|FATAL)\]',text):
        return False, 'failure marker in serial log'
    required = ('[fw-net] final map stage: 0x0000000000000007',
                '[net] firmware handoff verified; UC MMIO admitted',
                '[net] NIC admitted; acquiring address')
    if not all(x in text for x in required):
        return False, 'firmware handoff/NIC admission missing'
    addrs = re.findall(r'(?m)^\[net\] IPv4 (\d+\.\d+\.\d+\.\d+) port (\d+)\s*$',text)
    if not addrs:
        return False, 'no ready IPv4 address'
    try:
        for ip,port in addrs:
            a = ipaddress.IPv4Address(ip)
            if a.is_unspecified or a.is_multicast or a.is_loopback or not 1 <= int(port) <= 65535:
                raise ValueError('invalid address or port')
    except ValueError as e:
        return False,str(e)
    return True,'serial handoff and IPv4 admission; live API and manual checks still required'
