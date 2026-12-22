import unittest
from unittest.mock import patch

from app.collector import _approved_url, parse_proxy_links


class CollectorTests(unittest.TestCase):
    def test_parses_and_deduplicates_mtproto_links(self):
        text = (
            "tg://proxy?server=proxy.example&port=443&secret=abcdef "
            "tg://proxy?server=proxy.example&port=443&secret=abcdef"
        )
        result = parse_proxy_links(text, "feed-a")
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["kind"], "mtproto")
        self.assertEqual(result[0]["port"], 443)

    def test_parses_https_tme_mtproto_links(self):
        text = "https://t.me/proxy?server=proxy.example&port=443&secret=abcdef"
        result = parse_proxy_links(text, "feed-a")
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["kind"], "mtproto")

    def test_parses_socks5_deep_links(self):
        text = "tg://socks?server=socks.example&port=1080&user=demo&pass=secret"
        result = parse_proxy_links(text, "feed-a")
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["kind"], "socks5")
        self.assertEqual(result[0]["username"], "demo")
        self.assertEqual(result[0]["password"], "secret")

    def test_rejects_invalid_ports_and_missing_secret(self):
        text = (
            "tg://proxy?server=proxy.example&port=70000&secret=abcdef "
            "tg://proxy?server=proxy.example&port=443"
        )
        self.assertEqual(parse_proxy_links(text, "feed-a"), [])

    def test_private_proxy_literal_is_not_ingested(self):
        text = "tg://socks?server=127.0.0.1&port=1080"
        self.assertEqual(parse_proxy_links(text, "feed-a"), [])

    @patch("app.collector._public_host", return_value=True)
    def test_requires_https_and_exact_or_subdomain_allowlist(self, _):
        self.assertTrue(_approved_url("https://feeds.example.org/list.txt", {"example.org"}))
        self.assertFalse(_approved_url("http://feeds.example.org/list.txt", {"example.org"}))
        self.assertFalse(_approved_url("https://evil-example.org/list.txt", {"example.org"}))
        self.assertFalse(_approved_url("https://example.org.evil.test/list.txt", {"example.org"}))


if __name__ == "__main__":
    unittest.main()
