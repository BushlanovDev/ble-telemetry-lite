import contextlib
import io
import unittest
from unittest.mock import AsyncMock, patch

from tools import ble_config as cli


class Commands(unittest.IsolatedAsyncioTestCase):
    async def test_auto(self):
        args = cli.build_parser().parse_args(["baud", "auto"])
        client = AsyncMock()
        client.read_gatt_char.return_value = (115200).to_bytes(4, "little")
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(await args.func(client, args), 0)
        client.write_gatt_char.assert_awaited_once_with(cli.UUID_CHAR_BAUDRATE, bytes(4), response=False)

    async def test_diagnostics(self):
        args = cli.build_parser().parse_args(["diagnostics"])
        client = AsyncMock()
        client.read_gatt_char.return_value = b'{"version":1,"state":"LOCKED","mtu":67}'
        with contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(await args.func(client, args), 0)
        self.assertIn("LOCKED", output.getvalue())
        self.assertIn("67", output.getvalue())
        client.read_gatt_char.assert_awaited_once_with("0000fff5-0000-1000-8000-00805f9b34fb")

    async def test_missing_fff5(self):
        client = AsyncMock()
        client.read_gatt_char.side_effect = OSError("unavailable")
        with patch.object(cli, "BleakError", Exception), contextlib.redirect_stderr(io.StringIO()) as output:
            self.assertEqual(await cli.cmd_diagnostics(client, None), 1)
        self.assertIn("FFF5", output.getvalue())
