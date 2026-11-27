"""Versioned JSONL IPC shared by every Python worker (stdout plus audit file)."""
import json
import math
import os
from pathlib import Path
import sys
import threading
import time
from datetime import datetime, timezone
import traceback

PREFIX = '@@BOTTLE_EVENT@@'
_lock = threading.Lock()
_stop = threading.Event()
_event_file = None


class StopRequested(Exception):
    pass


def _clean(value):
    if isinstance(value, dict):
        return {str(k): _clean(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [_clean(v) for v in value]
    if isinstance(value, Path):
        return str(value.resolve())
    if isinstance(value, float) and not math.isfinite(value):
        return None
    if hasattr(value, 'item'):
        return _clean(value.item())
    return value


def set_event_file(path):
    global _event_file
    _event_file = Path(path).open('a', encoding='utf-8')


def emit(event, **payload):
    message = _clean({'protocol': 1, 'event': event,
                     'time': datetime.now(timezone.utc).isoformat(), **payload})
    line = json.dumps(message, ensure_ascii=False, allow_nan=False)
    with _lock:
        # Start on a clean line even if a library left an unfinished progress bar.
        print('\n' + PREFIX + line, flush=True)
        if _event_file:
            _event_file.write(line + '\n')
            _event_file.flush()
    return message


def check_stop():
    if _stop.is_set():
        raise StopRequested('Stop requested by desktop application')


def start_stop_listener():
    def listen():
        buffer = b''
        try:
            descriptor = sys.stdin.fileno()
            if os.name == 'nt':
                import ctypes
                import msvcrt
                from ctypes import wintypes
                peek = ctypes.WinDLL('kernel32', use_last_error=True).PeekNamedPipe
                peek.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                                 ctypes.c_void_p, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
                peek.restype = wintypes.BOOL
                handle = msvcrt.get_osfhandle(descriptor)
            while True:
                # A blocking CRT read on fd 0 can hold its descriptor lock while
                # imported libraries inspect stdin/isatty. Poll first on Windows.
                if os.name == 'nt':
                    available = wintypes.DWORD()
                    if not peek(handle, None, 0, None, ctypes.byref(available), None):
                        break
                    if not available.value:
                        time.sleep(.05)
                        continue
                    amount = min(4096, available.value)
                else:
                    import select
                    if not select.select([descriptor], [], [], .1)[0]:
                        continue
                    amount = 4096
                chunk = os.read(descriptor, amount)
                if not chunk:
                    break
                buffer = (buffer + chunk)[-32768:]
                while b'\n' in buffer:
                    line, buffer = buffer.split(b'\n', 1)
                    try:
                        if json.loads(line).get('command') == 'stop':
                            _stop.set()
                    except (ValueError, AttributeError):
                        pass
        except (OSError, ValueError, AttributeError):
            pass
    threading.Thread(target=listen, daemon=True).start()


def run_worker(function):
    start_stop_listener()
    try:
        function()
        return 0
    except StopRequested as error:
        emit('stopped', message=str(error))
        return 130
    except Exception as error:
        emit('error', message=str(error), error_type=type(error).__name__)
        traceback.print_exc(file=sys.stderr)
        return 1
    finally:
        if _event_file:
            _event_file.close()
