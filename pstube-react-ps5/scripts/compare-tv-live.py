"""Report SmartTube's transport and configured video track for one playback start."""
import argparse
import os
from pathlib import Path
import re
import selectors
import subprocess
import time

ROUTES = {
    "Loading regular video in dash format": "adaptive DASH",
    "Loading live video (current or past live stream) in dash format": "DASH manifest",
    "Loading video in sabr format": "SABR",
    "Loading live video (current or past live stream) in hls format": "HLS",
}
FORMAT = re.compile(r'format = Format\((\d+),[^,]*,[^,]*, (video/[\w.+-]+), [^,]*,[^\[]*\[(\d+), (\d+), ([\d.]+)\]')
PACKAGES = {"org.smarttube.stable", "org.smarttube.beta", "app.smarttube", "app.smarttube.fdroid",
            "com.liskovsoft.smarttubetv.beta", "com.teamsmart.videomanager.tv"}


AGE_CHECK = re.compile(r"\b(?:confirm your age|verify your age|AGE_CHECK_REQUIRED)\b", re.I)


def report(lines, observe=False):
    # Emit only normalized outcomes. Raw log lines can contain signed media URLs.
    verification = re.compile(r"sign in to confirm you.re not a bot|verification (required|pending)|LOGIN_REQUIRED", re.I)
    refusal = re.compile(r"(?:response code|status code|HTTP(?:/\d(?:\.\d)?)?)[: =]+(401|403)\b", re.I)
    route = None
    configured = None
    for line in lines:
        if "VideoLoaderController: Loading " in line:
            configured = None
            route = next((name for marker, name in ROUTES.items() if marker in line), None)
        if observe and AGE_CHECK.search(line):
            yield "TV reported an age confirmation request"
        elif observe and verification.search(line):
            yield "TV reported a sign-in or verification message"
        if observe and (error := refusal.search(line)):
            yield "TV reported HTTP " + error.group(1)
        if route and "configureCodec:" in line:
            track = FORMAT.search(line)
            if track:
                itag, codec, width, height, fps = track.groups()
                configured = f"{route} | {width}x{height} at {fps} fps | {codec} | video format {itag}"
                yield configured
                if not observe:
                    route = None
        if observe and configured and re.search(r"\brenderedFirstFrame\s*\[", line):
            yield "TV reported a first frame after configuring " + configured
            configured = None


def ps5_summary(path, broadcast):
    active = False
    reports = {}
    with path.open(errors="replace") as log:
        for line in log:
            if "=== PStube" in line:
                active = False
            if " native_ui_play " in line:
                active = (" id=" + broadcast + " ") in line
            if " youtube_resolution_stage " in line:
                active = (" id=" + broadcast + " ") in line
            if not active:
                continue
            if " youtube_profile profile=" in line and (" id=" + broadcast + " ") in line:
                if re.search(r" status=(LOGIN_REQUIRED|SIGN_IN_REQUIRED|AGE_CHECK_REQUIRED) ", line) and AGE_CHECK.search(line):
                    reports["PS5 player reported an age confirmation request"] = None
            if " youtube_resolve_stopped " in line:
                match = re.search(r"status=(LOGIN_REQUIRED|SIGN_IN_REQUIRED|AGE_CHECK_REQUIRED|CONTENT_CHECK_REQUIRED) authenticated=([01]) .*?viewer_action=1", line)
                if match:
                    scope = "signed-in" if match[2] == "1" else "guest"
                    reports[f"PS5 {scope} player response {match[1]} before playback"] = None
            if " native_live_format_menu " in line and (" broadcast=" + broadcast + " ") in line:
                match = re.search(r"rows=(\d+) highest=(\d+)", line)
                if match:
                    reports[f"PS5 Formats listed up to {match[2]}p across {match[1]} rows"] = None
            if " native_live_high_offer " in line:
                offer = re.search(r"itag=(\d+) .*? direct=([01]) sequence_url=([01])", line)
                if offer:
                    reports[f"PS5 advertised format {offer[1]}: direct URL present {offer[2]}, numbered URL present {offer[3]}"] = None
            if " native_live_dash_offers " in line:
                offers = re.search(r"count=(\d+) selected_template=(\d+)", line)
                if offers:
                    reports[f"PS5 DASH manifest offers {offers[1]}, selected template {offers[2]}"] = None
            if " native_live_verification_media " in line:
                match = re.search(r"video_itag=(\d+) status=(\d+) complete_scan=(\d).*?video_bytes=(\d+)", line)
                if match:
                    itag, status, complete, size = match.groups()
                    label = {"2":"pending","3":"required"}.get(status,"unknown")
                    kind = re.search(r"\brequest_kind=(audio_timing|audio_media|video_media)\b", line)
                    stage = kind[1].replace("_", " ") if kind else "unspecified"
                    reports[f"PS5 format {itag} verification {label}, request {stage}, video bytes in this response {size}, complete scan {complete}"] = None
            if " native_live_http playlist=0 status=403 " in line:
                reports["PS5 media request returned HTTP 403"] = None
            if " native_live_presented " in line:
                match = re.search(r"codec=(VP9|AVC|HEVC) width=(\d+) height=(\d+) transport=(HLS|numbered|DASH|SABR) broadcast=([A-Za-z0-9_-]{11})\b", line)
                if match and match[5] == broadcast:
                    reports[f"PS5 presented {match[2]}x{match[3]} {match[1]} over {match[4]}"] = None
    return list(reports)


def live_lines(proc, seconds):
    deadline = time.monotonic() + seconds
    pending = b""
    with selectors.DefaultSelector() as ready:
        ready.register(proc.stdout, selectors.EVENT_READ)
        while time.monotonic() < deadline and ready.select(max(0, deadline - time.monotonic())):
            data = os.read(proc.stdout.fileno(), 65536)
            if not data:
                break
            *lines, pending = (pending + data).split(b"\n")
            for line in lines:
                yield line.decode(errors="replace")


def capture(tv, observe, broadcast):
    if not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9.-]*(?::[0-9]{1,5})?', tv):
        raise ValueError("Invalid TV address.")
    target = tv if ":" in tv else tv + ":5555"
    adb = ["adb", "-s", target]
    subprocess.run(["adb", "connect", target], check=True, timeout=12)
    packages = subprocess.check_output(adb + ["shell", "pm", "list", "packages"], text=True, timeout=12)
    active = []
    for package in sorted(PACKAGES.intersection(row.removeprefix("package:") for row in packages.splitlines())):
        pid = subprocess.run(adb + ["shell", "pidof", package], capture_output=True, text=True, timeout=8)
        if pid.stdout.strip().isdigit():
            active.append(pid.stdout.strip())
    if len(active) != 1:
        raise ValueError("Open one SmartTube app on the TV and leave it on its browse screen.")
    # Start at the next whole TV-clock second so an older load cannot be matched.
    now = int(subprocess.check_output(adb + ["shell", "date", "+%s"], text=True, timeout=8))
    args = adb + ["logcat", "--pid=" + active[0], "-v", "epoch", "-T", f"{now+1}.000",
                  "*:V"]
    proc = subprocess.Popen(args, stdout=subprocess.PIPE)
    try:
        time.sleep(1.05)
        print("Now start " + (broadcast or "the affected live broadcast") + " in SmartTube.", flush=True)
        events = report(live_lines(proc, observe or 120), bool(observe))
        if observe:
            seen = set()
            for event in events:
                if event not in seen:
                    print(event, flush=True)
                    seen.add(event)
            if not seen:
                raise ValueError("No matching playback or status event observed during the capture.")
            return
        result = next(events, None)
        if result is None:
            raise ValueError("No new playback route with a configured video track was observed in two minutes.")
        print(result)
    finally:
        proc.terminate()
        proc.wait(timeout=5)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--tv", help="Android TV address with previously approved ADB access")
    source.add_argument("--log", type=Path, help="Read an existing SmartTube logcat capture")
    parser.add_argument("--observe", type=int, metavar="SECONDS", help="Observe track changes and explicit service errors for 10–180 seconds")
    parser.add_argument("--broadcast", help="Video ID to open on the TV and match in the PS5 log")
    parser.add_argument("--ps5-log", type=Path, help="Compare with this local PStube log for --broadcast")
    options = parser.parse_args()
    if options.observe is not None and not 10 <= options.observe <= 180:
        parser.error("--observe must be between 10 and 180 seconds")
    if options.broadcast and not re.fullmatch(r"[A-Za-z0-9_-]{11}", options.broadcast):
        parser.error("Expected an 11-character broadcast ID")
    if options.ps5_log and not options.broadcast:
        parser.error("--ps5-log needs --broadcast")
    try:
        if options.ps5_log:
            for event in ps5_summary(options.ps5_log, options.broadcast) or ["No matching PS5 playback events"]:
                print(event, flush=True)
        if options.log:
            with options.log.open(errors="replace") as log:
                results = list(dict.fromkeys(report(log, bool(options.observe))))
            if not results:
                raise ValueError("No matching playback start and configured video track in capture.")
            print("\n".join(results))
        else:
            capture(options.tv, options.observe, options.broadcast)
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
