# Windows serial chat client

Optional Japanese-language Tkinter client for VMware named pipes. Requires Windows Python with Tkinter and pywin32.

```powershell
python -m pip install pywin32
python llmasm_chat_v021.py
```

Set the Pipe field to `\\.\pipe\llmasm-uefi` for UEFI (the original default is `\\.\pipe\llmasm`). Connect, send lowercase `a` and wait for the guest prompt. Enter commands or UTF-8 text one line at a time. The client is included as source; no EXE is distributed. This is the existing v0.2.1 client, not a newly tested build.
