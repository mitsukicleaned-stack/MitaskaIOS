import socket
import unittest
from unittest.mock import patch

from app.network_safety import UnsafeEndpoint, normalize_proxy_host, resolve_public_proxy


def answer(ip):
    family = socket.AF_INET6 if ":" in ip else socket.AF_INET
    return family, socket.SOCK_STREAM, 6, "", (ip, 443)


class PublicProxyTests(unittest.TestCase):
    def test_rejects_non_global_literals_and_aliases(self):
        for host in ("127.0.0.1", "169.254.1.1", "10.0.0.1", "100.64.0.1",
                     "::1", "::ffff:127.0.0.1", "224.0.0.1", "ff02::1",
                     "192.0.2.1", "localhost", "127.1", "2130706433",
                     "http://example.org", "proxy.example%wlan0"):
            with self.subTest(host=host), self.assertRaises(UnsafeEndpoint):
                normalize_proxy_host(host)

    @patch("app.network_safety.socket.getaddrinfo")
    def test_rejects_mixed_public_and_private_dns_answers(self, lookup):
        lookup.return_value = [answer("8.8.8.8"), answer("10.0.0.1")]
        with self.assertRaises(UnsafeEndpoint):
            resolve_public_proxy("test.example", 443)
        lookup.assert_called_once()

    @patch("app.network_safety.socket.getaddrinfo")
    def test_returns_only_pinned_literal(self, lookup):
        lookup.return_value = [answer("8.8.8.8"), answer("1.1.1.1")]
        self.assertEqual(resolve_public_proxy("test.example", 443), "8.8.8.8")
        lookup.assert_called_once()

    @patch("app.network_safety.socket.getaddrinfo")
    def test_global_ip_does_not_call_dns(self, lookup):
        self.assertEqual(resolve_public_proxy("8.8.8.8", 443), "8.8.8.8")
        lookup.assert_not_called()

    @patch("app.network_safety.socket.getaddrinfo", side_effect=socket.gaierror())
    def test_dns_failure_is_inconclusive(self, lookup):
        with self.assertRaises(UnsafeEndpoint):
            resolve_public_proxy("test.example", 443)
