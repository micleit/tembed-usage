from contextlib import nullcontext
from pathlib import Path
from tempfile import TemporaryDirectory
import io
import json
import unittest
from unittest.mock import Mock, patch, call

import bridge
from tools import install


class Providers(unittest.TestCase):
    def test_codex_uses_duration_not_order(self):
        data = {"limitId": "codex",
                "secondary": {"windowDurationMins": 300, "usedPercent": 16, "resetsAt": 500},
                "primary": {"windowDurationMins": 10080, "usedPercent": 92, "resetsAt": 900}}
        group = bridge.codex_group(data)
        self.assertEqual(group.short, bridge.Window(84, 500))
        self.assertEqual(group.week, bridge.Window(8, 900))
        data["limitId"] = "review"
        self.assertIsNone(bridge.codex_group(data))

    def test_codex_rpc(self):
        process = Mock(stdin=io.BytesIO(), stdout=Mock())
        process.poll.return_value = 0
        response = {"id": 1, "result": {"rateLimitsByLimitId": {
            "codex": {"primary": {"windowDurationMins": 300, "usedPercent": 23}}}}}
        replies = [b'{"id":0,"result":{}}\n', json.dumps(response).encode()+b'\n']
        with patch("bridge.subprocess.Popen", return_value=nullcontext(process)), \
             patch("bridge.select.select", return_value=([True],[],[])), \
             patch("bridge.os.read",side_effect=replies):
            self.assertEqual(bridge.read_codex().short.left,77)
        self.assertEqual([json.loads(line)["method"] for line in process.stdin.getvalue().splitlines()],
                         ["initialize", "initialized", "account/rateLimits/read"])

    def test_groups_unknowns_and_resets(self):
        groups = bridge.agy_groups({"command": {"data": {"groups": [
            {"name": "Claude and GPT models", "buckets": [
                {"window": "5h", "remaining_fraction": 0}]},
            {"name": "Gemini Models", "buckets": [
                {"window": "weekly", "remaining_fraction": 1},
                {"window": "5h", "remaining_fraction": .435, "reset_time": "2026-01-01T00:00:00Z"}]},
            {"name": "Unknown", "buckets": [{"window":"5h"}]},
        ]}}})
        self.assertEqual(len(groups),2)
        self.assertEqual(groups[0].short,bridge.Window(44,1767225600))
        self.assertEqual(groups[0].week.left,100)
        self.assertEqual(groups[1].short.left,0)
        self.assertEqual(groups[1].week.left,-1)
        self.assertIsNone(bridge.codex_group({"primary":{"windowDurationMins":300,"usedPercent":101}}))

    def test_history_distinguishes_missing_and_zero(self):
        feed = bridge.Feed()
        feed.record(0,[bridge.Group("Codex",bridge.Window(71))],6000)
        feed.record(0,[bridge.Group("Codex",bridge.Window(0))],7200)
        with patch("bridge.time.time",return_value=7200):
            row = feed.packet().decode().strip().split("|")
        self.assertEqual(row[:6],["Q1","7200","7200","0","Codex","0"])
        self.assertEqual(row[-1],"ff"*27+"47ff00")

    def test_credit_history_survives_restart_and_ignores_topups(self):
        with TemporaryDirectory() as folder:
            feed = bridge.Feed(folder)
            start = bridge.timestamp("2026-12-22T12:00:00-05:00")
            for i, amount in enumerate(["100.789", "98.789", "208.789", "208.289"]):
                group = bridge.codex_group({"primary": {"windowDurationMins": 300, "usedPercent": 99},
                                            "credits": {"balance": amount}}, "test")
                feed.record(0, [group], start+i*120)
            self.assertTrue(feed.packet().startswith(b"Q1|"))
            fields = feed.packet(True).decode().split("|")
            self.assertEqual(fields[4:8], ["20829","250","-1","1"])
            self.assertEqual(bridge.Ledger(folder).fields(group)[-1], 250)
            feed.record(0, [bridge.Group("Codex", balance=1000000, account="other")],start+480)
            self.assertEqual(feed.ledger.fields(feed.groups[0][0])[1],0)

    def test_credit_average_excludes_partial_day(self):
        ledger = bridge.Ledger()
        start = bridge.timestamp("2026-12-22T23:58:00-05:00")
        for i in range(723):
            group = bridge.Group("Codex",balance=100000000-i*10000)
            ledger.update(group,start+120*i)
        self.assertEqual(ledger.fields(group)[1:4],[2,720,0])
        self.assertEqual(bridge.balance_of({"unlimited":True}),-2)
        self.assertEqual(bridge.balance_of({"balance":None}),-1)

    def test_endpoint_requires_exact_bearer(self):
        for auth, code in [("",401),("Bearer wrong",401),("Bearer example",200)]:
            handler = object.__new__(bridge.Handler)
            handler.server = Mock(auth=b"Bearer example",feed=bridge.Feed())
            handler.path = "/v1/tembed-usage"
            handler.headers = {"Authorization":auth}
            handler.send_response = handler.send_error = Mock()
            handler.send_header = handler.end_headers = Mock()
            handler.wfile = io.BytesIO()
            handler.do_GET()
            handler.send_response.assert_called_once_with(code)
            self.assertEqual(bool(handler.wfile.getvalue()),code == 200)


class Installer(unittest.TestCase):
    @staticmethod
    def port(*lines):
        usb = Mock()
        usb.readline.side_effect = lines
        usb.__enter__ = Mock(return_value=usb)
        usb.__exit__ = Mock(return_value=False)
        return usb

    def test_pair_only_after_identification(self):
        key = b"a"*32+b"b"*32
        usb = self.port(b"ESP-ROM:esp32s3-20210327\r\n",b"PAIRED\n",b"TEMBED-USAGE/1\r\n",b"PAIRED\n")
        log = []
        with patch("tools.install.board_port",return_value="usb"), \
             patch("tools.install.serial.Serial",return_value=usb):
            install.pair(key, report=log.append)
        self.assertEqual(usb.write.call_args_list, [call(b"\nVIEWER?\n"),
                         call(b"KEY " + key[:32]), call(key[32:]+b"\n")])
        self.assertNotIn(key.decode(), " ".join(log))

    def test_reset_reconnects_on_a_new_port(self):
        boot = self.port(b"waiting for download\n", OSError("disconnected"))
        app = self.port(b"TEMBED-USAGE/1\n", b"PAIRED\n")
        log = []
        with patch("tools.install.board_port",side_effect=["old","new"]), \
             patch("tools.install.serial.Serial",side_effect=[boot, app]), \
             patch("tools.install.time.sleep"):
            install.pair(b"a"*64,report=log.append)
        self.assertTrue(any("RESET" in line for line in log))
        self.assertEqual(boot.write.call_args_list,[call(b"\nVIEWER?\n")])
        self.assertEqual(app.port,"new")

    def test_storage_error_stops_retries(self):
        usb = self.port(b"TEMBED-USAGE/1\n", b"nvs_set_str fail\n")
        with patch("tools.install.board_port",return_value="usb"), \
             patch("tools.install.serial.Serial",return_value=usb), \
             self.assertRaisesRegex(ValueError, "save the key"):
            install.pair(b"0"*64, report=lambda _: None)

    def test_matching_study_layout_writes_only_application(self):
        rom = Mock(CHIP_NAME="ESP32-S3")
        with TemporaryDirectory() as temp, patch("tools.install.BUILD", Path(temp)), \
                patch("tools.install.esptool") as tool, patch("tools.install.time.sleep"):
            (install.BUILD/"partitions.bin").write_bytes(b"matching partitions")
            (install.BUILD/"firmware.bin").write_bytes(b"test app")
            tool.detect_chip.return_value = nullcontext(rom)
            tool.detect_flash_size.return_value = "16MB"
            tool.read_flash.return_value = (install.BUILD/"partitions.bin").read_bytes()
            install.flash("usb",False)
            self.assertEqual([a for a, _ in tool.write_flash.call_args.args[1]], [0x10000])
            tool.verify_flash.assert_called_once()
            tool.reset_chip.assert_called_once_with(rom)


if __name__ == "__main__":
    unittest.main()
