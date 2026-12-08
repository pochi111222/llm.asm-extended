import subprocess, sys
symbols = {}
for line in subprocess.check_output(['nm', '-n', sys.argv[1]], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)
start, end = (symbols[k] for k in ('ap_blob_start', 'ap_blob_end'))
assert 0 < end-start <= 4096
slots = [symbols[k]-start for k in ('ap_mail_cr3','ap_mail_stack','ap_mail_entry')]
assert all(0 <= s <= end-start-8 and s % 8 == 0 for s in slots)
assert len(set(slots)) == 3
print('PASS: AP trampoline object size and mailbox layout')
