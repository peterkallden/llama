"""Shared local subprocess helpers for agent transport smoke fixtures."""
import queue
import threading


def readline_with_timeout(stream, timeout=30):
    """Read a pipe on platforms where select only accepts sockets."""
    result = queue.Queue(maxsize=1)

    def read():
        try:
            result.put((stream.readline(), None))
        except Exception as error:
            result.put((None, error))

    threading.Thread(target=read, daemon=True).start()
    try:
        line, error = result.get(timeout=timeout)
    except queue.Empty as error:
        raise TimeoutError("stdio response timed out") from error
    if error:
        raise error
    if not line:
        raise EOFError("stdio exited; inspect diagnostic log")
    return line
