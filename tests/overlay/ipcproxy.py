#!/usr/bin/env python3
# Forwards a Unix socket to another one: ipcproxy.py <listen-path> <target-path>. Killing it drops every connection
# at once, like a window manager restarting in place on the same IPC socket (`i3-msg restart`).
import asyncio
import os
import sys

LISTEN, TARGET = sys.argv[1], sys.argv[2]


async def pipe(reader, writer):
    try:
        while data := await reader.read(65536):
            writer.write(data)
            await writer.drain()
    except ConnectionError:
        pass
    finally:
        writer.close()


async def client(reader, writer):
    try:
        up_reader, up_writer = await asyncio.open_unix_connection(TARGET)
    except OSError:
        writer.close()
        return
    await asyncio.gather(pipe(reader, up_writer), pipe(up_reader, writer))


async def main():
    if os.path.exists(LISTEN):
        os.unlink(LISTEN)
    server = await asyncio.start_unix_server(client, LISTEN)
    async with server:
        await server.serve_forever()


asyncio.run(main())
