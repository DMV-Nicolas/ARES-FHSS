"""Shared serial transaction for every endpoint that talks to the module.

Contract (stories #1/#2): each command carries a transaction id that the
module echoes in its reply. The reader only delivers the reply whose id
matches AND whose type is one of the expected ones, so the late reply of a
timed-out transaction can never impersonate the next one and a spontaneous
line (stats, hop) cannot swallow the real answer. A dead port raises HTTP
503; a silent module returns None and each caller maps it to its own
timeout error. Any exit path leaves no armed reply slot.
"""

import asyncio
import itertools
import json

import serial
from fastapi import HTTPException

REPLY_TIMEOUT_S = 2


def create_serial_transact(serial_link, reader, transaction_lock):
    next_transaction_id = itertools.count(1)

    async def transact(write_payload, expected_types=("ok", "error")):
        """Writes one command and returns its reply line (or None)."""
        transaction_id = next(next_transaction_id)
        payload = dict(write_payload)
        payload["id"] = transaction_id
        line = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))

        loop = asyncio.get_running_loop()
        async with transaction_lock:
            reader.expect_reply(
                expected_types=expected_types, transaction_id=transaction_id
            )
            try:
                await loop.run_in_executor(None, serial_link.write_line, line)
                return await loop.run_in_executor(
                    None, reader.wait_reply, REPLY_TIMEOUT_S
                )
            except serial.SerialException as error:
                raise HTTPException(status_code=503, detail=f"Serial error: {error}")
            finally:
                # any exit path (success, timeout, cancel, serial error) must
                # leave no armed reply slot behind
                reader.cancel_expect()

    return transact
