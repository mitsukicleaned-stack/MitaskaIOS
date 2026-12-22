import unittest
import asyncio
from unittest.mock import AsyncMock, patch

from telethon import connection

from app.telegram_checker import check, client_options
from app.network_safety import UnsafeEndpoint


class TelegramCheckerTests(unittest.TestCase):
    def test_mtproto_uses_randomized_intermediate_for_dd_secret(self):
        options = client_options(
            {"kind": "mtproto", "host": "proxy.example", "port": 443,
             "secret": "dd" + "ab" * 16},
            12345, "a" * 32,
        )
        self.assertIs(options["connection"], connection.ConnectionTcpMTProxyRandomizedIntermediate)
        self.assertEqual(options["proxy"], ("proxy.example", 443, "dd" + "ab" * 16))

    def test_mtproto_uses_intermediate_for_legacy_secret(self):
        options = client_options(
            {"kind": "mtproto", "host": "proxy.example", "port": 443,
             "secret": "ab" * 16},
            12345, "a" * 32,
        )
        self.assertIs(options["connection"], connection.ConnectionTcpMTProxyIntermediate)

    def test_socks5_uses_remote_dns_and_optional_credentials(self):
        options = client_options(
            {"kind": "socks5", "host": "socks.example", "port": 1080,
             "username": "user", "password": "pass"},
            12345, "a" * 32,
        )
        self.assertEqual(options["proxy"]["proxy_type"], "socks5")
        self.assertTrue(options["proxy"]["rdns"])
        self.assertEqual(options["proxy"]["username"], "user")

    @patch("app.telegram_checker.TelegramClient")
    @patch("app.telegram_checker.resolve_public_proxy", return_value="8.8.8.8")
    def test_client_receives_pinned_address(self, resolve, constructor):
        client = constructor.return_value
        client.connect = AsyncMock()
        client.disconnect = AsyncMock()
        client.side_effect = AsyncMock()
        result = asyncio.run(check({"kind": "socks5", "host": "proxy.example", "port": 1080},
                                   12345, "a" * 32))
        self.assertEqual(constructor.call_args.kwargs["proxy"]["addr"], "8.8.8.8")
        self.assertTrue(result["reachable"])

    @patch("app.telegram_checker.TelegramClient")
    @patch("app.telegram_checker.resolve_public_proxy", side_effect=UnsafeEndpoint("unsafe"))
    def test_unsafe_dns_never_constructs_client(self, resolve, constructor):
        result = asyncio.run(check({"kind": "socks5", "host": "proxy.example", "port": 1080},
                                   12345, "a" * 32))
        self.assertIsNone(result)
        constructor.assert_not_called()


if __name__ == "__main__":
    unittest.main()
