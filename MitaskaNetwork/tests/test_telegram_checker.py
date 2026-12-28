import unittest

from telethon import connection

from app.telegram_checker import client_options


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


if __name__ == "__main__":
    unittest.main()
