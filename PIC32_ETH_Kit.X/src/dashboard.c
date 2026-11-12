/*******************************************************************************
  Web IoT Dashboard Module Source File

  File Name:
    dashboard.c

  Summary:
  Lightweight embedded HTTP dashboard for the PIC32 Ethernet Starter Kit.

  Description:
  A small single-page app served over HTTP/1.0, with three routes:

    GET /            -> the SPA shell: left-hand tab nav (Overview, MCU
                         Resources, Console, Config) plus the CSS and JS
                         that drive it. Entirely a compile-time constant
                         string (flash/.rodata) — no RAM cost, and it
                         doesn't change at runtime, so there's no reason
                         to render it.
    GET /api/status  -> a small JSON object with everything that DOES
                         change at runtime: link/IP/uptime/frame counters,
                         switch/LED state, RAM/heap/stack/CPU estimates,
                         and a tail of the system log mirror.
                         The page's JS polls this every ~1.5s and updates
                         the DOM in place — no full reloads.
    GET /cmd?cmd=... -> applies a LED control command (same "?cmd="
                         convention as before) and returns a tiny ack;
                         the page's JS re-polls /api/status right after.

  Sending is spread across multiple Dashboard_Tasks() calls: the TCP TX
  window can fill up before a whole segment is queued, so each segment
  tracks how much of itself has been queued so far and keeps retrying on
  subsequent calls until it's all been handed to the stack. Disconnecting
  before that point would silently drop the rest of the segment, which is
  what caused an earlier revision of this page to arrive truncated.

  RAM budget note: this target's RAM is already heavily committed to the
  TCP/IP stack, USB, and crypto buffers, leaving very little headroom for
  the C call stack. The SPA shell and the JSON's fixed scaffolding are
  therefore kept as flash-resident string literals wherever possible;
  only the actual dynamic values (a few hundred bytes at most) are ever
  rendered into a RAM buffer, and that buffer is reused (never held
  concurrently) across the JSON body and the console-tail copy.
******************************************************************************/

#include "dashboard.h"
#include "definitions.h"
#include "ethernet.h"
#include "console.h"
#include "main.h"
#include "nvm_flash.h"
#include "usb_storage.h"
#include "system/fs/sys_fs.h"
#include <stdio.h>
#include <string.h>

/* --------------------------------------------------------------------------
   Static content (flash/.rodata — no RAM cost)
   -------------------------------------------------------------------------- */

/* The whole single-page app: HTML + CSS + JS. Nothing in here changes at
   runtime, so it's sent byte-for-byte from flash; only /api/status
   carries live data. */
static const char DASH_SHELL[] =
    "HTTP/1.0 200 OK\r\n"
    "Content-Type: text/html\r\n"
    "Connection: close\r\n"
    "\r\n"
    "<!DOCTYPE html><html><head><title>PIC32 Dashboard</title>"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<link rel=\"icon\" href=\"data:,\">"
    "<style>"
    ":root{"
    "--bg:#0a0e17;--panel:#111827;--panel2:#0d1420;--border:#1f2a3d;"
    "--text:#e8eef8;--muted:#8b98ad;--dim:#5b6779;"
    "--cyan:#38bdf8;--violet:#8b5cf6;--green:#22c55e;--red:#ef4444;--amber:#f59e0b;"
    "}"
    "*{box-sizing:border-box;margin:0;padding:0}"
    "html{color-scheme:dark}"
    "body{"
    "background:"
    "radial-gradient(1000px 500px at 85% -10%,rgba(56,189,248,.10),transparent 60%),"
    "radial-gradient(800px 450px at -10% 105%,rgba(139,92,246,.10),transparent 60%),"
    "var(--bg);"
    "color:var(--text);"
    "font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,'Helvetica Neue',Arial,sans-serif;"
    "font-size:14px;min-height:100vh;"
    "}"
    ".app{display:flex;min-height:100vh}"
    "/* ---------- sidebar ---------- */"
    "nav{width:216px;flex:none;background:rgba(13,20,32,.85);backdrop-filter:blur(8px);"
    "border-right:1px solid var(--border);padding:20px 12px;display:flex;flex-direction:column;gap:2px;"
    "position:sticky;top:0;height:100vh}"
    ".brand{display:flex;align-items:center;gap:10px;padding:4px 8px 18px;border-bottom:1px solid var(--border);margin-bottom:14px}"
    ".brand .logo{width:34px;height:34px;border-radius:9px;flex:none;"
    "background:linear-gradient(135deg,var(--cyan),var(--violet));"
    "display:flex;align-items:center;justify-content:center;color:#04121e;font-weight:800;font-size:15px}"
    ".brand b{font-size:13px;letter-spacing:.02em;display:block}"
    ".brand span{font-size:10.5px;color:var(--muted)}"
    "nav button.tab{display:flex;align-items:center;gap:10px;background:none;border:none;color:var(--muted);"
    "text-align:left;padding:9px 12px;font-size:13px;cursor:pointer;border-radius:8px;font-weight:500;"
    "transition:background .15s,color .15s}"
    "nav button.tab svg{width:16px;height:16px;flex:none;opacity:.8}"
    "nav button.tab:hover{color:var(--text);background:rgba(56,189,248,.06)}"
    "nav button.tab.active{color:var(--cyan);background:rgba(56,189,248,.10)}"
    ".conn{margin-top:auto;padding:10px 12px;border-top:1px solid var(--border);"
    "font-size:11px;color:var(--muted);display:flex;align-items:center;gap:8px}"
    ".dot{width:8px;height:8px;border-radius:50%;background:var(--green);flex:none;"
    "box-shadow:0 0 0 0 rgba(34,197,94,.5);animation:pulse 2s infinite}"
    ".dot.off{background:var(--red);animation:none;box-shadow:none}"
    "@keyframes pulse{0%{box-shadow:0 0 0 0 rgba(34,197,94,.45)}70%{box-shadow:0 0 0 7px rgba(34,197,94,0)}100%{box-shadow:0 0 0 0 rgba(34,197,94,0)}}"
    "/* ---------- main ---------- */"
    "main{flex:1;padding:26px 28px 40px;min-width:0;max-width:1180px}"
    "header.top{display:flex;align-items:baseline;justify-content:space-between;flex-wrap:wrap;gap:8px;margin-bottom:22px}"
    "h1{font-size:21px;font-weight:700;letter-spacing:-.01em}"
    ".sub{color:var(--muted);font-size:12.5px;margin-top:3px}"
    ".page{display:none;animation:fade .25s ease}"
    ".page.active{display:block}"
    "@keyframes fade{from{opacity:0;transform:translateY(4px)}to{opacity:1;transform:none}}"
    "/* ---------- cards ---------- */"
    ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(158px,1fr));gap:12px;margin-bottom:16px}"
    ".card{background:linear-gradient(180deg,rgba(255,255,255,.025),transparent 40%),var(--panel);"
    "border:1px solid var(--border);border-radius:13px;padding:14px 16px;"
    "transition:border-color .2s,transform .2s}"
    ".card:hover{border-color:#2b3a52}"
    ".card .lbl{display:flex;align-items:center;gap:7px;font-size:10.5px;color:var(--muted);"
    "text-transform:uppercase;letter-spacing:.07em;font-weight:600;margin-bottom:8px}"
    ".card .val{font-size:19px;font-weight:700;font-variant-numeric:tabular-nums;word-break:break-word}"
    ".card .val small{font-size:12px;color:var(--muted);font-weight:500}"
    ".card.wide{grid-column:1/-1}"
    ".ok{color:var(--green)}.bad{color:var(--red)}.acc{color:var(--cyan)}"
    ".bar{height:5px;border-radius:3px;background:#1c2536;margin-top:10px;overflow:hidden}"
    ".bar i{display:block;height:100%;border-radius:3px;width:0;"
    "background:linear-gradient(90deg,var(--cyan),var(--violet));transition:width .5s ease}"
    ".bar i.warn{background:linear-gradient(90deg,var(--amber),var(--red))}"
    "/* ---------- panels & controls ---------- */"
    ".panel{background:linear-gradient(180deg,rgba(255,255,255,.025),transparent 40%),var(--panel);"
    "border:1px solid var(--border);border-radius:13px;padding:18px;margin-bottom:16px}"
    ".panel h2{font-size:14px;font-weight:600;margin-bottom:4px}"
    ".panel .hint{font-size:12px;color:var(--muted);margin-bottom:14px}"
    ".row{display:flex;align-items:center;gap:14px;flex-wrap:wrap}"
    ".chip{display:inline-flex;align-items:center;gap:6px;background:var(--panel2);border:1px solid var(--border);"
    "border-radius:7px;padding:5px 11px;font-size:12px;font-weight:600;font-variant-numeric:tabular-nums}"
    ".btn{background:rgba(56,189,248,.12);color:var(--cyan);border:1px solid rgba(56,189,248,.3);"
    "padding:8px 14px;border-radius:8px;font-weight:600;font-size:12.5px;cursor:pointer;transition:all .15s}"
    ".btn:hover{background:rgba(56,189,248,.22)}"
    ".btn.danger{background:rgba(239,68,68,.10);color:var(--red);border-color:rgba(239,68,68,.3)}"
    ".btn.danger:hover{background:rgba(239,68,68,.2)}"
    "/* toggle switch */"
    ".sw{position:relative;width:44px;height:24px;flex:none;cursor:pointer}"
    ".sw input{position:absolute;width:1px;height:1px;padding:0;margin:-1px;overflow:hidden;"
    "clip:rect(0,0,0,0);white-space:nowrap;border:0}"
    ".sw input:focus-visible+i{outline:2px solid var(--cyan);outline-offset:3px}"
    ".sw i{position:absolute;inset:0;background:#26314a;border-radius:20px;transition:background .2s}"
    ".sw i:after{content:'';position:absolute;width:18px;height:18px;border-radius:50%;background:#8b98ad;"
    "top:3px;left:3px;transition:all .2s}"
    ".sw input:checked+i{background:var(--cyan)}"
    ".sw input:checked+i:after{transform:translateX(20px);background:#04121e}"
    "/* switch indicators */"
    ".inds{display:flex;gap:10px}"
    ".ind{flex:1;min-width:76px;background:var(--panel2);border:1px solid var(--border);border-radius:10px;"
    "padding:12px;text-align:center}"
    ".ind .led{width:10px;height:10px;border-radius:50%;background:#26314a;margin:0 auto 8px;transition:all .2s}"
    ".ind.on .led{background:var(--amber);box-shadow:0 0 8px rgba(245,158,11,.7)}"
    ".ind b{font-size:11px;color:var(--muted);display:block;text-transform:uppercase;letter-spacing:.06em}"
    ".ind span{font-size:13px;font-weight:700}"
    ".ind.on span{color:var(--amber)}"
    "/* sparkline */"
    "canvas.spark{width:100%;height:110px;display:block}"
    ".legend{display:flex;gap:16px;font-size:11.5px;color:var(--muted);margin-top:8px}"
    ".legend i{width:9px;height:9px;border-radius:2px;display:inline-block;margin-right:5px}"
    "/* ---------- console ---------- */"
    ".term{background:#05080d;border:1px solid var(--border);border-radius:12px;overflow:hidden}"
    ".term .tbar{display:flex;align-items:center;gap:7px;padding:10px 14px;background:var(--panel2);border-bottom:1px solid var(--border)}"
    ".tbar i{width:11px;height:11px;border-radius:50%}"
    ".tbar i:nth-child(1){background:#ff5f57}.tbar i:nth-child(2){background:#febc2e}.tbar i:nth-child(3){background:#28c840}"
    ".tbar span{margin-left:8px;font-size:11.5px;color:var(--muted);font-family:Consolas,Menlo,monospace}"
    "pre#consoleBox{background:#05080d;color:#4ade80;padding:16px;height:360px;overflow-y:auto;"
    "font-family:Consolas,Menlo,'Courier New',monospace;font-size:12.5px;line-height:1.55;"
    "white-space:pre-wrap;word-break:break-all;margin:0}"
    "pre#consoleBox::-webkit-scrollbar{width:9px}"
    "pre#consoleBox::-webkit-scrollbar-thumb{background:#26314a;border-radius:5px}"
    "/* ---------- usb host ---------- */"
    ".filelist{display:flex;flex-direction:column;gap:4px;margin-top:10px;max-height:300px;overflow-y:auto}"
    ".frow{display:flex;align-items:center;gap:10px;padding:8px 12px;background:var(--panel2);"
    "border:1px solid var(--border);border-radius:9px;cursor:pointer;font-size:13px}"
    ".frow:hover{border-color:var(--cyan)}"
    ".frow .fname{font-family:Consolas,Menlo,monospace;flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
    ".frow .fsize{color:var(--muted);font-size:11.5px;white-space:nowrap}"
    ".frow .fic{color:var(--cyan);flex:none}"
    "pre#u-preview{background:#05080d;color:#4ade80;padding:16px;height:220px;overflow-y:auto;"
    "font-family:Consolas,Menlo,'Courier New',monospace;font-size:12.5px;line-height:1.55;"
    "white-space:pre-wrap;word-break:break-all;margin:0;border-radius:12px;border:1px solid var(--border)}"
    "/* ---------- config ---------- */"
    ".cfg{width:100%;border-collapse:collapse;font-size:13px}"
    ".cfg td{padding:9px 4px;border-bottom:1px solid var(--border);vertical-align:top}"
    ".cfg td:first-child{color:var(--muted);width:190px;font-weight:500}"
    ".cfg td code{background:var(--panel2);border:1px solid var(--border);padding:1px 6px;border-radius:5px;"
    "font-family:Consolas,Menlo,monospace;font-size:12px;color:var(--cyan)}"
    "pre#storageOut{background:#05080d;border:1px solid var(--border);border-radius:10px;color:#9be7ff;"
    "padding:12px;min-height:42px;max-height:180px;overflow:auto;margin-top:12px;"
    "font-family:Consolas,Menlo,monospace;font-size:12px;line-height:1.5;white-space:pre-wrap;word-break:break-all}"
    "h3.sec{font-size:14px;font-weight:600;margin:22px 0 10px}"
    "footer{margin-top:34px;color:var(--dim);font-size:11px;text-align:center}"
    "@media(max-width:760px){"
    ".app{flex-direction:column}"
    "nav{width:100%;height:auto;position:static;display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:2px;padding:10px}"
    ".brand{grid-column:1/-1;width:auto;border-bottom:none;margin-bottom:6px;padding-bottom:6px}"
    "nav button.tab{justify-content:center;gap:6px;padding:8px 4px;white-space:nowrap;font-size:11.5px}"
    ".conn{display:none}"
    "main{padding:18px 16px}"
    "}"
    "@media(max-width:380px){nav button.tab svg{display:none}}"
    "</style></head><body>"
    "<div class=\"app\">"
    "<nav>"
    "<div class=\"brand\"><div class=\"logo\">&#9889;</div><div><b>PIC32 ESK II</b><span>Ethernet Starter Kit</span></div></div>"
    "<button class=\"tab active\" data-tab=\"overview\"><svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\"><rect x=\"3\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/><rect x=\"14\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/><rect x=\"3\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/><rect x=\"14\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/></svg>Overview</button>"
    "<button class=\"tab\" data-tab=\"mcu\"><svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\"><rect x=\"6\" y=\"6\" width=\"12\" height=\"12\" rx=\"2\"/><path d=\"M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4\"/></svg>Resources</button>"
    "<button class=\"tab\" data-tab=\"usb\"><svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\"><rect x=\"8\" y=\"2\" width=\"8\" height=\"5\" rx=\"1\"/><path d=\"M10 7v9M14 7v9M12 16v6\"/><circle cx=\"10\" cy=\"18\" r=\"1\" fill=\"currentColor\" stroke=\"none\"/><circle cx=\"14\" cy=\"18\" r=\"1\" fill=\"currentColor\" stroke=\"none\"/></svg>USB Host</button>"
    "<button class=\"tab\" data-tab=\"console\"><svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\"><rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"2\"/><path d=\"M7 9l3 3-3 3M12 15h5\"/></svg>Console</button>"
    "<button class=\"tab\" data-tab=\"config\"><svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\"><path d=\"M4 6h16M4 12h16M4 18h16\"/><circle cx=\"9\" cy=\"6\" r=\"2\" fill=\"currentColor\" stroke=\"none\"/><circle cx=\"15\" cy=\"12\" r=\"2\" fill=\"currentColor\" stroke=\"none\"/><circle cx=\"7\" cy=\"18\" r=\"2\" fill=\"currentColor\" stroke=\"none\"/></svg>Config</button>"
    "<div class=\"conn\"><i class=\"dot\" id=\"connDot\"></i><span id=\"connTxt\" role=\"status\" aria-live=\"polite\">connecting&#8230;</span></div>"
    "</nav>"
    "<main>"
    "<section id=\"overview\" class=\"page active\">"
    "<header class=\"top\"><div><h1>Board Overview</h1><p class=\"sub\">Live status &#183; refreshes every 1.5 s</p></div><span class=\"chip\" id=\"v-fw\">fw &#8212;</span></header>"
    "<div class=\"grid\">"
    "<div class=\"card\"><div class=\"lbl\">Link</div><div class=\"val\" id=\"v-link\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">IP Address</div><div class=\"val acc\" id=\"v-ip\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Uptime</div><div class=\"val\" id=\"v-up\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">RX / TX Frames</div><div class=\"val\" id=\"v-frames\">&mdash;</div></div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>LED Control</h2>"
    "<p class=\"hint\">LED1&#8211;3 &middot; 3 display modes &middot; 4 speed steps</p>"
    "<div class=\"row\">"
    "<label class=\"sw\"><input type=\"checkbox\" id=\"ledToggle\" aria-label=\"Toggle all LEDs\" onchange=\"ledSwitch(this.checked)\"><i></i></label>"
    "<span class=\"chip\" id=\"ledStateChip\">LEDs &mdash;</span>"
    "<button class=\"btn\" onclick=\"cmd('mode')\">Mode: <span id=\"v-mode\">&mdash;</span></button>"
    "<button class=\"btn\" onclick=\"cmd('speed')\">Speed: <span id=\"v-speed\">&mdash;</span></button>"
    "</div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>Switches</h2>"
    "<p class=\"hint\">Hold SW1 for 5 s to reboot the board</p>"
    "<div class=\"inds\">"
    "<div class=\"ind\" id=\"ind1\"><i class=\"led\"></i><b>SW1</b><span>&mdash;</span></div>"
    "<div class=\"ind\" id=\"ind2\"><i class=\"led\"></i><b>SW2</b><span>&mdash;</span></div>"
    "<div class=\"ind\" id=\"ind3\"><i class=\"led\"></i><b>SW3</b><span>&mdash;</span></div>"
    "</div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>Activity</h2>"
    "<p class=\"hint\">Main-loop rate and estimated CPU load (last ~60 s)</p>"
    "<canvas class=\"spark\" id=\"spark\" role=\"img\" aria-label=\"Loop rate and CPU load history\"></canvas>"
    "<div class=\"legend\"><span><i style=\"background:var(--cyan)\"></i>Loop rate (iter/s)</span><span><i style=\"background:var(--violet)\"></i>CPU load (%)</span></div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>System</h2>"
    "<div class=\"row\"><span class=\"chip\" id=\"v-usb\">USB storage &#8212;</span></div>"
    "<div class=\"row\">"
    "<button class=\"btn danger\" onclick=\"doReset()\">Reboot Board</button>"
    "<span class=\"hint\" style=\"margin:0\">Graceful ~500 ms delayed reset via <code>/api/reset</code></span>"
    "</div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>Firmware Update (OTA)</h2>"
    "<p class=\"hint\">Upload the application .bin (flat, bootloader-offset image). The board stages it, verifies CRC32, swaps via the bootloader and reboots &#8212; allow ~15 s.</p>"
    "<div class=\"row\">"
    "<input type=\"file\" id=\"otaFile\" accept=\".bin\" style=\"color:var(--muted);font-size:12px\">"
    "<button class=\"btn\" onclick=\"otaUpload()\">Upload & Flash</button>"
    "<span class=\"chip\" id=\"otaStatus\">idle</span>"
    "</div>"
    "</div>"
    "</section>"
    "<section id=\"mcu\" class=\"page\">"
    "<header class=\"top\"><div><h1>MCU Resources</h1><p class=\"sub\">RAM/flash/stack are build-exact; CPU load is a self-calibrated estimate (no RTOS idle task)</p></div></header>"
    "<div class=\"grid\">"
    "<div class=\"card\"><div class=\"lbl\">RAM Used</div><div class=\"val\" id=\"r-ram\">&mdash;</div><div class=\"bar\"><i id=\"r-rambar\"></i></div></div>"
    "<div class=\"card\"><div class=\"lbl\">Flash Used</div><div class=\"val\" id=\"r-flash\">&mdash;</div><div class=\"bar\"><i id=\"r-flashbar\"></i></div></div>"
    "<div class=\"card\"><div class=\"lbl\">Stack Used &#8776;</div><div class=\"val\" id=\"r-stack\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Heap Reserved</div><div class=\"val\" id=\"r-heap\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Loop Rate</div><div class=\"val\" id=\"r-loop\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">CPU Load est.</div><div class=\"val\" id=\"r-cpu\">&mdash;</div><div class=\"bar\"><i id=\"r-cpubar\"></i></div></div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>Load History</h2>"
    "<canvas class=\"spark\" id=\"spark2\" role=\"img\" aria-label=\"Loop rate and CPU load history\"></canvas>"
    "<div class=\"legend\"><span><i style=\"background:var(--cyan)\"></i>Loop rate (iter/s)</span><span><i style=\"background:var(--violet)\"></i>CPU load (%)</span></div>"
    "</div>"
    "</section>"
    "<section id=\"usb\" class=\"page\">"
    "<header class=\"top\"><div><h1>USB Host Storage</h1><p class=\"sub\">Mass-storage class host &#183; read-only FAT access &#183; Type-A port</p></div><span class=\"chip\" id=\"u-state\">&#8212;</span></header>"
    "<div class=\"grid\">"
    "<div class=\"card\"><div class=\"lbl\">Drive Status</div><div class=\"val\" id=\"u-status\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Capacity</div><div class=\"val acc\" id=\"u-cap\">&mdash;</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Filesystem</div><div class=\"val\" id=\"u-fs\">FAT12/16/32</div></div>"
    "<div class=\"card\"><div class=\"lbl\">Mount Point</div><div class=\"val\" id=\"u-path\">/mnt/usb</div></div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>Files</h2>"
    "<p class=\"hint\">Root directory of the attached drive &#183; click a file to preview its first 128 bytes</p>"
    "<div class=\"row\"><button class=\"btn\" onclick=\"usbLoad()\">Refresh</button><span class=\"chip\" id=\"u-count\">&mdash;</span></div>"
    "<div id=\"u-list\" class=\"filelist\"></div>"
    "</div>"
    "<div class=\"panel\">"
    "<h2>File Preview</h2>"
    "<pre id=\"u-preview\" class=\"term-box\">&#8212;</pre>"
    "</div>"
    "</section>"
    "<section id=\"console\" class=\"page\">"
    "<header class=\"top\"><div><h1>USB CDC Console</h1><p class=\"sub\">Live tail of USB-serial output, independent of an attached terminal</p></div></header>"
    "<div class=\"term\">"
    "<div class=\"tbar\"><i></i><i></i><i></i><span>usb-cdc &middot; /dev/ttyACM &#183; last 512 B</span></div>"
    "<pre id=\"consoleBox\"></pre>"
    "</div>"
    "</section>"
    "<section id=\"config\" class=\"page\">"
    "<header class=\"top\"><div><h1>Build Configuration</h1><p class=\"sub\">Compile-time features &#8212; fixed for this firmware image</p></div></header>"
    "<div class=\"panel\"><table class=\"cfg\">"
    "<tr><td>MCU</td><td>PIC32MX795F512L @ 80 MHz (FPLLIDIV=2, FPLLMUL=20, FPLLODIV=1)</td></tr>"
    "<tr><td>Ethernet MAC</td><td>PIC32 internal ETHMAC, RMII (FMIIEN=0)</td></tr>"
    "<tr><td>Ethernet PHY</td><td>DP83848, Auto-MDIX enabled</td></tr>"
    "<tr><td>TCP/IP modules</td><td>IPv4, ICMP, ARP, TCP, UDP, DNS Client/Server, Announce, Berkeley API</td></tr>"
    "<tr><td>DHCP Client</td><td>Disabled (static IP)</td></tr>"
    "<tr><td>USB</td><td>Full-Speed Host, USB Mass Storage Class</td></tr>"
    "<tr><td>Timers</td><td>TMR2 = SYS_TIME (1 ms base), TMR3 = LED tick (polled, no IRQ)</td></tr>"
    "<tr><td>Filesystem</td><td>Read-only FatFs v0.15 volume at <code>/mnt/usb</code> (FAT12/16/32)</td></tr>"
    "<tr><td>Crypto</td><td>wolfCrypt WCCB initialized</td></tr>"
    "<tr><td>RTOS</td><td>FreeRTOS linked, scheduler NOT started &#8212; bare-metal cooperative main loop</td></tr>"
    "<tr><td>Switches</td><td>SW1/SW2/SW3 (RD6/RD7/RD13), software-debounced. Hold SW1 5 s to reset</td></tr>"
    "<tr><td>LEDs</td><td>LED1&#8211;3, 3 display modes, 4 speed steps</td></tr>"
    "</table></div>"
    "<h3 class=\"sec\">REST API</h3>"
    "<div class=\"panel\"><table class=\"cfg\">"
    "<tr><td><code>GET /api/status</code></td><td>Full status, including USB storage state and system log tail</td></tr>"
    "<tr><td><code>GET /api/leds</code></td><td>LED state: <code>{mode, speed, allOn}</code></td></tr>"
    "<tr><td><code>GET /api/switches</code></td><td>Switch state: <code>{sw1, sw2, sw3, resetHoldMs, resetThresholdMs}</code></td></tr>"
    "<tr><td><code>GET /api/resources</code></td><td><code>{ramUsed, ramTotal, ramPct, heapReserved, flashUsed, flashTotal, flashPct, stackUsed, loopRate, cpuLoad}</code></td></tr>"
    "<tr><td><code>GET /api/network</code></td><td><code>{link, ip, uptime, rx, tx}</code></td></tr>"
    "<tr><td><code>GET /api/usbstatus</code></td><td>USB drive state, mount flag and capacity in KiB</td></tr>"
    "<tr><td><code>GET /api/usbfiles?path=...</code></td><td>Bounded directory listing (8.3 names, max 16 entries)</td></tr>"
    "<tr><td><code>GET /api/usbfile?path=...</code></td><td>Read up to 128 B from a USB-root file as hex</td></tr>"
    "<tr><td><code>GET /api/usbdebug?stage=N</code></td><td>FatFs probe: 0=geometry, 1=opendir, 2=readdir</td></tr>"
    "<tr><td><code>GET /api/reset</code></td><td>Delayed board reset (~500 ms). Returns <code>{reset:true}</code></td></tr>"
    "<tr><td><code>GET /cmd?cmd=&#8230;</code></td><td><code>toggle</code> / <code>mode</code> / <code>speed</code> LED actions (204)</td></tr>"
    "</table></div>"
    "<footer>PIC32MX795F512L &middot; Harmony v3 TCP/IP &middot; bare-metal cooperative loop</footer>"
    "</section>"
    "</main>"
    "</div>"
    "<script>"
    "var N=40,histRate=[],histLoad=[];"
    "function $(id){return document.getElementById(id);}"
    "function fmtUp(s){var d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60),x=s%60;"
    "return (d?d+'d ':0)+(h?h+'h ':0)+(m?m+'m ':0)+x+'s';}"
    "function fmtB(b){return b>=1048576?(b/1048576).toFixed(1)+' MB':b>=1024?(b/1024).toFixed(1)+' KB':b+' B';}"
    "function setTxt(id,t){var e=$(id);if(e.textContent!==t)e.textContent=t;}"
    "function escH(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/\"/g,'&quot;');}"
    "var _uf=[];"
    "function showTab(n){document.querySelectorAll('.page').forEach(function(p){p.classList.remove('active');});"
    "document.querySelectorAll('.tab').forEach(function(t){t.classList.remove('active');});"
    "$(n).classList.add('active');document.querySelector('[data-tab=\"'+n+'\"]').classList.add('active');}"
    "document.querySelectorAll('.tab').forEach(function(t){t.addEventListener('click',function(){showTab(t.dataset.tab);if(t.dataset.tab==='usb')usbLoad();});});"
    "var usbDir='';"
    "async function usbLoad(sub){usbDir=sub||'';"
    "try{var s=await fetch('/api/usbstatus').then(function(r){return r.json();});"
    "setTxt('u-state',s.status||'?');"
    "var st=$('u-state');st.className='chip '+(s.mounted?'ok':'warn');"
    "setTxt('u-status',s.mounted?'Mounted':'no drive');"
    "setTxt('u-cap',s.capacityKB?fmtB(s.capacityKB*1024):'-');"
    "if(!s.mounted){$('u-list').innerHTML='<div class=\"hint\">No mounted drive - attach a FAT-formatted USB stick to the Type-A port.</div>';$('u-count').textContent='-';return;}"
    "var f=await fetch('/api/usbfiles'+(usbDir?('?path='+encodeURIComponent(usbDir)):'')).then(function(r){return r.json();});"
    "if(!f.ok){$('u-list').innerHTML='<div class=\"hint\">Listing failed ('+(f.status||'error')+')</div>';return;}"
    "setTxt('u-count',f.count+' items'+(usbDir?' in /'+usbDir:' in root'));"
    "var h='';if(usbDir)h+='<div class=\"frow\" onclick=\"usbLoad(\\'\\')\"><span class=\"fic\">&#8592;</span><span class=\"fname\">.. (up)</span></div>';"
    "_uf=f.files||[];"
    "_uf.forEach(function(e,i){"
    "h+='<div class=\"frow\" onclick=\"usbPick('+i+')\">'"
    "+'<span class=\"fic\">'+(e.d?'&#128449;':'&#128196;')+'</span>'"
    "+'<span class=\"fname\">'+escH(e.n)+'</span><span class=\"fsize\">'+(e.d?'dir':fmtB(e.s))+'</span></div>';});"
    "$('u-list').innerHTML=h||'<div class=\"hint\">Empty directory.</div>';"
    "}catch(e){setTxt('u-state','error');}}"
    "async function usbPick(i){var e=_uf[i];if(!e)return;"
    "if(e.d){usbLoad(usbDir?usbDir+'/'+e.n:e.n);return;}"
    "usbOpen(e.n,e.s||0);}"
    "async function usbOpen(name,size,isDir){"
    "var p=usbDir?usbDir+'/'+name:name;"
    "$('u-preview').textContent='reading '+p+'...';"
    "try{var r=await fetch('/api/usbfile?path='+encodeURIComponent(p)).then(function(x){return x.json();});"
    "if(!r.ok){$('u-preview').textContent='read failed: '+(r.status||'error');return;}"
    "var bytes=[];for(var i=0;i<r.hex.length;i+=2)bytes.push(parseInt(r.hex.substr(i,2),16));"
    "var txt='',prn=true;for(var j=0;j<bytes.length;j++){if(bytes[j]<9||bytes[j]>126)prn=false;}"
    "if(prn){for(var k=0;k<bytes.length;k++)txt+=String.fromCharCode(bytes[k]);}"
    "else{var lines=[];for(var o=0;o<bytes.length;o+=16){var hx='',as='';"
    "for(var m=0;m<16;m++){if(o+m<bytes.length){var b=bytes[o+m];hx+=(b<16?'0':'')+b.toString(16)+' ';as+=(b>=32&&b<=126)?String.fromCharCode(b):'.';}}"
    "lines.push(('000'+o.toString(16)).slice(-4)+'  '+hx+' '+as);}"
    "txt=lines.join('\\n');}"
    "$('u-preview').textContent=txt+'\\n['+r.bytes+' bytes read]';"
    "}catch(e){$('u-preview').textContent='read error';}}"
    "function cmd(c){fetch('/cmd?cmd='+c).then(poll).catch(poll);}"
    "function ledSwitch(on){var t=$('ledToggle');t.checked=!on;cmd('toggle');}"
    "function doReset(){if(confirm('Reboot the board now?')){fetch('/api/reset').catch(function(){});}}"
    "async function otaUpload(){var f=$('otaFile').files[0];if(!f){setTxt('otaStatus','choose a .bin first');return;}"
    "setTxt('otaStatus','uploading '+f.size+' B...');"
    "try{var r=await fetch('/api/firmware/'+f.size,{method:'POST',body:f});var j=await r.json();"
    "if(j.staged){setTxt('otaStatus','staged crc '+j.crc+' - swapping...');setTimeout(function(){location.reload();},12000);}"
    "else{setTxt('otaStatus','failed: '+(j.err||'unknown'));}}catch(e){setTxt('otaStatus','upload error');}}"
    "function push(arr,v){arr.push(v);if(arr.length>N)arr.shift();}"
    "function drawSpark(cv,series){var dpr=window.devicePixelRatio||1,w=cv.clientWidth,h=cv.clientHeight;"
    "if(!w)return;cv.width=w*dpr;cv.height=h*dpr;var x=cv.getContext('2d');x.scale(dpr,dpr);"
    "x.strokeStyle='#1f2a3d';x.lineWidth=1;x.beginPath();"
    "for(var g=1;g<4;g++){x.moveTo(0,h*g/4+.5);x.lineTo(w,h*g/4+.5);}x.stroke();"
    "series.forEach(function(s){var d=s.d,mx=1,i;for(i=0;i<d.length;i++)if(d[i]>mx)mx=d[i];"
    "x.strokeStyle=s.c;x.lineWidth=2;x.lineJoin='round';x.beginPath();"
    "for(i=0;i<d.length;i++){var px=i/(N-1)*w,py=h-4-(d[i]/mx)*(h-10);i?x.lineTo(px,py):x.moveTo(px,py);}"
    "x.stroke();});}"
    "function redraw(){drawSpark($('spark'),[{d:histRate,c:'#38bdf8'},{d:histLoad,c:'#8b5cf6'}]);"
    "drawSpark($('spark2'),[{d:histRate,c:'#38bdf8'},{d:histLoad,c:'#8b5cf6'}]);}"
    "window.addEventListener('resize',redraw);"
    "function poll(){fetch('/api/status').then(function(r){return r.json();}).then(function(d){"
    "$('connDot').classList.remove('off');setTxt('connTxt','live - polling');"
    " setTxt('v-fw','fw '+(d.fw||'?'));"
    "setTxt('v-usb','USB storage '+(d.usbStorage||'starting'));"
    "setTxt('v-link',d.link?'ONLINE':'OFFLINE');$('v-link').className='val '+(d.link?'ok':'bad');"
    "setTxt('v-ip',d.ip);setTxt('v-up',fmtUp(d.uptime));"
    "setTxt('v-frames',d.rx.toLocaleString()+' / '+d.tx.toLocaleString());"
    "var lt=$('ledToggle');if(document.activeElement!==lt)lt.checked=!!d.allLeds;"
    "setTxt('ledStateChip','LEDs '+(d.allLeds?'ON':'OFF'));"
    "setTxt('v-mode',d.ledMode);setTxt('v-speed',d.speed+' ms');"
    "['1','2','3'].forEach(function(i){var p=d['sw'+i],e=$('ind'+i);"
    "e.classList.toggle('on',!!p);e.querySelector('span').textContent=p?'PRESSED':'-';});"
    "setTxt('r-ram',d.ramPct+'%');$('r-ram').innerHTML=d.ramPct+'% <small>'+fmtB(d.ramUsed)+' / '+fmtB(d.ramTotal)+'</small>';"
    "$('r-rambar').style.width=d.ramPct+'%';$('r-rambar').className=d.ramPct>85?'warn':'';"
    "$('r-flash').innerHTML=d.flashPct+'% <small>'+fmtB(d.flashUsed)+' / '+fmtB(d.flashTotal)+'</small>';"
    "$('r-flashbar').style.width=d.flashPct+'%';"
    "setTxt('r-stack',fmtB(d.stackUsed));setTxt('r-heap',fmtB(d.heapReserved));"
    "$('r-loop').innerHTML=d.loopRate.toLocaleString()+' <small>iter/s</small>';"
    "$('r-cpu').innerHTML=d.cpuLoad+'%';$('r-cpubar').style.width=d.cpuLoad+'%';"
    "$('r-cpubar').className=d.cpuLoad>85?'warn':'';"
    "push(histRate,d.loopRate);push(histLoad,d.cpuLoad);redraw();"
    "var box=$('consoleBox'),atBottom=Math.abs(box.scrollHeight-box.scrollTop-box.clientHeight)<12;"
    "box.textContent=d.console;if(atBottom)box.scrollTop=box.scrollHeight;"
    "}).catch(function(){$('connDot').classList.add('off');setTxt('connTxt','connection lost');});}"
    "poll();setInterval(poll,1500);"
    "</script>"
    "</body></html>";

/* Static JSON response header (content-type differs from the shell's). */
static const char DASH_JSON_HEAD[] =
    "HTTP/1.0 200 OK\r\n"
    "Content-Type: application/json\r\n"
    "Connection: close\r\n"
    "\r\n";

/* Closes the JSON object opened by Dashboard_BuildJsonBody()'s trailing
   "console":" — the console value itself is streamed separately. */
static const char DASH_JSON_FOOT[] = "\"}";

/* Tiny static ack for /cmd — the page doesn't need HTML back, just
   something to resolve the fetch() promise before it re-polls status. */
static const char DASH_CMD_ACK[] =
    "HTTP/1.0 204 No Content\r\n"
    "Connection: close\r\n"
    "\r\n";

/* --------------------------------------------------------------------------
   Internal state
   -------------------------------------------------------------------------- */
static TCP_SOCKET g_dashSocket = INVALID_SOCKET;

typedef enum
{
    DASH_SEG_NONE = 0,
    DASH_SEG_SHELL,        /* GET /            -> DASH_SHELL (flash)        */
    DASH_SEG_JSON_HEAD,    /* GET /api/...     -> DASH_JSON_HEAD (flash)     */
    DASH_SEG_JSON_BODY,    /*                     dynamic fields (RAM)      */
    DASH_SEG_JSON_CONSOLE, /*                     escaped console tail      */
    DASH_SEG_JSON_FOOT,    /*                     DASH_JSON_FOOT (flash)    */
    DASH_SEG_CMD_ACK       /* GET /cmd?cmd=... -> DASH_CMD_ACK (flash)       */
} DashSegment;

/* Function pointer for building the dynamic JSON body into g_scratch.
   Set at route time, called when DASH_SEG_JSON_BODY starts. */
typedef size_t (*JsonBodyBuilder)(void);
static JsonBodyBuilder g_jsonBodyBuilder  = NULL;
static bool            g_jsonHasConsole   = false;

static DashSegment  g_dashSeg     = DASH_SEG_NONE;

/* Generic flat-buffer segment cursor, used by every segment except
   DASH_SEG_JSON_CONSOLE (which streams with on-the-fly JSON escaping and
   so can't track progress as a simple byte count of the source). */
static const char  *g_dashSegData = NULL;
static size_t       g_dashSegLen  = 0U;
static size_t       g_dashSegSent = 0U;

/* Request buffer — only need the request line, headers are discarded. */
#define DASH_REQ_BUFFER_SIZE     160U

/* Scratch buffer shared (never concurrently) between:
     - rendering the dynamic JSON fields (DASH_SEG_JSON_BODY), and
     - holding the raw console-mirror copy just before streaming it out
       with escaping (DASH_SEG_JSON_CONSOLE).
   Worst case for the JSON fields is ~380 bytes (see dashboard.c commit
   history for the sizing math); sized with margin. Also comfortably
   covers a full CONSOLE_MIRROR_SIZE (512 byte) copy and a bounded
   USB directory listing (~16 entries). */
#define DASH_SCRATCH_BUFFER_SIZE 1024U
static char g_scratch[DASH_SCRATCH_BUFFER_SIZE];

/* Requested TX buffer size for the socket (default is only 512 bytes). */
#define DASH_TX_BUFFER_SIZE      1024U

/* Raw (unescaped) console tail + read cursor for DASH_SEG_JSON_CONSOLE. */
static size_t g_consoleRawLen = 0U;
static size_t g_consoleRawPos = 0U;

/* --------------------------------------------------------------------------
   OTA firmware upload (POST /api/firmware/<size>).

   The client streams the raw application binary (flat image, offset 0 =
   NVM_APP_BASE) as the POST body. Headers are skipped by scanning for the
   "\r\n\r\n" terminator, then every received byte is appended to the OTA
   staging flash region (page-erased on first touch, word-programmed).
   When the declared size has been received: CRC32 the staged image, write
   the bootloader flag page, answer, and request a board reset - the
   bootloader then copies staging -> application and jumps.
   -------------------------------------------------------------------------- */
typedef enum
{
    DASH_FW_IDLE = 0,
    DASH_FW_HEADERS,     /* consuming request headers                      */
    DASH_FW_BODY         /* streaming body bytes into the staging region   */
} DashFwState;

static DashFwState g_fwState      = DASH_FW_IDLE;
static NVM_STREAM  g_fwStream;
static uint32_t    g_fwSize       = 0U;   /* expected body size (from URL) */
static uint32_t    g_fwReceived   = 0U;   /* body bytes appended so far    */
static uint32_t    g_fwHdrMatch   = 0U;   /* rolling "\r\n\r\n" match len  */
static uint32_t    g_fwAckSize    = 0U;   /* staged size for the ack JSON  */
static uint32_t    g_fwAckCrc     = 0U;   /* staged CRC32 for the ack JSON */

/* Requested RX buffer size for the dashboard socket (default 512 is tight
   while the uploader stalls on page erases; TCP flow control would still
   cope, but the extra 512 B of stack heap removes the stalls entirely). */
#define DASH_RX_BUFFER_SIZE      1024U

/* --------------------------------------------------------------------------
   Build the dynamic JSON fields (everything except the console tail) into
   g_scratch. Ends with the opening of the "console" string value so the
   escaped tail can be streamed directly after it. Returns the length.
   -------------------------------------------------------------------------- */
static size_t Dashboard_BuildJsonBody(void)
{
    char ipBuf[16];
    (void)Ethernet_GetIpString(ipBuf, sizeof(ipBuf));

    bool     linkUp    = Ethernet_IsLinkUp();
    uint32_t uptimeSec = Main_GetUptimeMs() / 1000U;

    uint32_t ramUsed    = Main_GetStaticRamUsedBytes();
    uint32_t ramTotal   = Main_GetRamTotalBytes();
    uint32_t ramPct     = (ramTotal > 0U) ? ((ramUsed * 100U) / ramTotal) : 0U;

    /* Flash usage isn't runtime-computable without a linker-exported
       "end of .text/.rodata" symbol (this linker script doesn't provide
       one) — reported as of the last build instead. Keep in sync with
       the map file if buffer sizes change meaningfully. */
    const uint32_t flashUsed  = 239883U;
    const uint32_t flashTotal = 532480U;
    uint32_t flashPct = (flashUsed * 100U) / flashTotal;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"link\":%d,\"ip\":\"%s\",\"uptime\":%lu,\"rx\":%u,\"tx\":%u,"
        "\"fw\":\"" FW_VERSION "\","
        "\"sw1\":%d,\"sw2\":%d,\"sw3\":%d,"
        "\"ledMode\":\"%s\",\"speed\":%lu,\"allLeds\":%d,"
        "\"ramUsed\":%lu,\"ramTotal\":%lu,\"ramPct\":%lu,\"heapReserved\":%lu,"
        "\"flashUsed\":%lu,\"flashTotal\":%lu,\"flashPct\":%lu,"
        "\"stackUsed\":%lu,\"loopRate\":%lu,\"cpuLoad\":%lu,"
        "\"usbStorage\":\"%s\",\"stage\":%lu,"
        "\"console\":\"",
        linkUp ? 1 : 0,
        ipBuf,
        (unsigned long)uptimeSec,
        (unsigned)ETHFRMRXOK,
        (unsigned)ETHFRMTXOK,
        (SWITCH1_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH2_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH3_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        Main_GetLedModeName(),
        (unsigned long)Main_GetSpeedMs(),
        Main_GetAllLedsOn() ? 1 : 0,
        (unsigned long)ramUsed, (unsigned long)ramTotal, (unsigned long)ramPct,
        (unsigned long)Main_GetHeapReservedBytes(),
        (unsigned long)flashUsed, (unsigned long)flashTotal, (unsigned long)flashPct,
        (unsigned long)Main_GetApproxStackUsedBytes(),
        (unsigned long)Main_GetLoopRate(),
        (unsigned long)Main_GetCpuLoadPercent(),
        USBStorage_StatusString(),
        (unsigned long)g_loopStage);
    #pragma GCC diagnostic pop

    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    return (size_t)len;
}

/* --------------------------------------------------------------------------
   RESTful API JSON body builders — one per resource-oriented endpoint.
   Each writes into g_scratch and returns the length. These are set as
   g_jsonBodyBuilder at route time.
   -------------------------------------------------------------------------- */

/* GET /api/leds — LED state and control */
static size_t Dashboard_BuildLedsJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"mode\":\"%s\",\"speed\":%lu,\"allOn\":%d}",
        Main_GetLedModeName(),
        (unsigned long)Main_GetSpeedMs(),
        Main_GetAllLedsOn() ? 1 : 0);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/switches — switch state + reset hold progress */
static size_t Dashboard_BuildSwitchesJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"sw1\":%d,\"sw2\":%d,\"sw3\":%d,"
        "\"resetHoldMs\":%lu,\"resetThresholdMs\":%lu}",
        (SWITCH1_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH2_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH3_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (unsigned long)Main_GetResetSwitchHoldMs(),
        (unsigned long)Main_GetResetHoldThresholdMs());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/resources — MCU resource metrics */
static size_t Dashboard_BuildResourcesJson(void)
{
    uint32_t ramUsed    = Main_GetStaticRamUsedBytes();
    uint32_t ramTotal   = Main_GetRamTotalBytes();
    uint32_t ramPct     = (ramTotal > 0U) ? ((ramUsed * 100U) / ramTotal) : 0U;
    const uint32_t flashUsed  = 239883U;
    const uint32_t flashTotal = 532480U;
    uint32_t flashPct = (flashUsed * 100U) / flashTotal;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ramUsed\":%lu,\"ramTotal\":%lu,\"ramPct\":%lu,"
        "\"heapReserved\":%lu,"
        "\"flashUsed\":%lu,\"flashTotal\":%lu,\"flashPct\":%lu,"
        "\"stackUsed\":%lu,\"loopRate\":%lu,\"cpuLoad\":%lu}",
        (unsigned long)ramUsed, (unsigned long)ramTotal, (unsigned long)ramPct,
        (unsigned long)Main_GetHeapReservedBytes(),
        (unsigned long)flashUsed, (unsigned long)flashTotal, (unsigned long)flashPct,
        (unsigned long)Main_GetApproxStackUsedBytes(),
        (unsigned long)Main_GetLoopRate(),
        (unsigned long)Main_GetCpuLoadPercent());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/network — network status */
static size_t Dashboard_BuildNetworkJson(void)
{
    char ipBuf[16];
    (void)Ethernet_GetIpString(ipBuf, sizeof(ipBuf));

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"link\":%d,\"ip\":\"%s\",\"uptime\":%lu,\"rx\":%u,\"tx\":%u}",
        Ethernet_IsLinkUp() ? 1 : 0,
        ipBuf,
        (unsigned long)(Main_GetUptimeMs() / 1000U),
        (unsigned)ETHFRMRXOK,
        (unsigned)ETHFRMTXOK);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/reset — ack before the delayed reset fires */
static size_t Dashboard_BuildResetJson(void)
{
    const char body[] = "{\"reset\":true}";
    memcpy(g_scratch, body, sizeof(body) - 1);
    return sizeof(body) - 1;
}

static uint8_t g_usbFileBuf[128];
static char    g_usbFilePath[USB_STORAGE_PATH_MAX + 1U];
static int     g_usbDebugStage = 0;
static size_t  Dashboard_AppendJsonStr(char *dst, size_t dstSize, size_t pos,
                                       const char *src);

static size_t Dashboard_AppendHex(char *dst, size_t dstSize, size_t pos, uint8_t byte)
{
    static const char hex[] = "0123456789abcdef";

    if (pos + 2U >= dstSize)
    {
        return pos;
    }
    dst[pos++] = hex[(byte >> 4) & 0x0FU];
    dst[pos++] = hex[byte & 0x0FU];
    dst[pos]   = '\0';
    return pos;
}

/* GET /api/usbfile?path=<relative> — bounded read from the mounted USB
   volume root, returned as hex so binary files are safe in JSON. */
static size_t Dashboard_BuildUsbFileJson(void)
{
    size_t bytesRead = 0U;
    bool   ok        = false;
    size_t pos;

    if (g_usbFilePath[0] != '\0')
    {
        ok = USBStorage_ReadFile(g_usbFilePath, g_usbFileBuf,
                                 sizeof(g_usbFileBuf), &bytesRead);
    }

    if (!ok)
    {
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wformat-truncation"
        int len = snprintf(g_scratch, sizeof(g_scratch),
            "{\"ok\":false,\"status\":\"%s\",\"fsErr\":%d,\"bytes\":0}",
            USBStorage_StatusString(), USBStorage_LastFileError());
        #pragma GCC diagnostic pop
        if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
        {
            len = (int)sizeof(g_scratch) - 1;
        }
        return (size_t)len;
    }

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"bytes\":%lu,\"hex\":\"",
        USBStorage_StatusString(), (unsigned long)bytesRead);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    pos = (size_t)len;
    for (size_t i = 0U; i < bytesRead; i++)
    {
        pos = Dashboard_AppendHex(g_scratch, sizeof(g_scratch), pos, g_usbFileBuf[i]);
    }

    if (pos + 2U < sizeof(g_scratch))
    {
        g_scratch[pos++] = '"';
        g_scratch[pos++] = '}';
        g_scratch[pos]   = '\0';
    }
    return pos;
}

/* GET /api/usbdebug?stage=N — granular FatFs probe for field debugging.
   stage 0 = geometry, 1 = opendir/closedir, 2 = readdir x4. */
static size_t Dashboard_BuildUsbDebugJson(void)
{
    int probeRc = USBStorage_DebugProbe(g_usbDebugStage,
                                        g_scratch, sizeof(g_scratch));
    size_t len;

    if (probeRc == 0)
    {
        len = strlen(g_scratch);
    }
    else
    {
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wformat-truncation"
        int w = snprintf(g_scratch, sizeof(g_scratch),
            "{\"stage\":%d,\"err\":\"not-mounted-or-bad-args\"}",
            g_usbDebugStage);
        #pragma GCC diagnostic pop
        len = (w < 0) ? 0U : ((size_t)w < sizeof(g_scratch) ? (size_t)w
                                                            : sizeof(g_scratch) - 1U);
    }
    return len;
}

/* GET /api/usbstatus — drive state + capacity for the USB Host tab. */
static size_t Dashboard_BuildUsbStatusJson(void)
{
    uint32_t capacityKB = 0U;
    bool     haveCap    = USBStorage_GetCapacityKB(&capacityKB);

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"mounted\":%s,"
        "\"capacityKB\":%lu,\"fs\":\"FAT\",\"path\":\"" USB_STORAGE_MOUNT_PATH "\"}",
        USBStorage_StatusString(),
        USBStorage_IsMounted() ? "true" : "false",
        haveCap ? (unsigned long)capacityKB : 0UL);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/usbfiles?path=<dir> — bounded directory listing as JSON.
   The path is parsed at route time into g_usbFilePath ("" = root). */
static size_t Dashboard_BuildUsbFilesJson(void)
{
    static USB_STORAGE_DIR_ENTRY dirEntries[16U];
    size_t count;
    size_t pos;
    size_t i;

    count = USBStorage_ListDir(g_usbFilePath, dirEntries,
                               (sizeof(dirEntries) / sizeof(dirEntries[0])));

    if (count == (size_t)-1)
    {
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wformat-truncation"
        int len = snprintf(g_scratch, sizeof(g_scratch),
            "{\"ok\":false,\"status\":\"%s\",\"fsErr\":%d,\"count\":0,\"files\":[]}",
            USBStorage_StatusString(), (int)SYS_FS_Error());
        #pragma GCC diagnostic pop
        if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
        {
            len = (int)sizeof(g_scratch) - 1;
        }
        return (size_t)len;
    }

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"fsErr\":%d,\"count\":%lu,\"files\":[",
        USBStorage_StatusString(), USBStorage_LastDirError(),
        (unsigned long)count);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    pos = (size_t)len;
    for (i = 0U; i < count; i++)
    {
        size_t wrote;
        if (pos + 2U >= sizeof(g_scratch))
        {
            break;  /* scratch full — serve what fits */
        }
        wrote = (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
            "%s{\"n\":", (i > 0U) ? "," : "");
        pos = (wrote < (sizeof(g_scratch) - pos)) ? pos + wrote
                                                : sizeof(g_scratch);
        pos = Dashboard_AppendJsonStr(g_scratch, sizeof(g_scratch), pos,
                                      dirEntries[i].name);
        if (pos >= sizeof(g_scratch))
        {
            break;
        }
        wrote = (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
            ",\"s\":%lu,\"d\":%s}",
            (unsigned long)dirEntries[i].size,
            dirEntries[i].isDir ? "true" : "false");
        pos = (wrote < (sizeof(g_scratch) - pos)) ? pos + wrote
                                                : sizeof(g_scratch);
    }

    if (pos + 2U < sizeof(g_scratch))
    {
        g_scratch[pos++] = ']';
        g_scratch[pos++] = '}';
        g_scratch[pos]   = '\0';
    }
    return pos;
}

/* POST /api/firmware/<size> — final ack after the image is staged and the
   bootloader flag written; the board resets ~500 ms later. */
static size_t Dashboard_BuildFwJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"staged\":true,\"size\":%lu,\"crc\":%lu,\"applying\":true}",
        (unsigned long)g_fwAckSize,
        (unsigned long)g_fwAckCrc);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* Upload failed ack (NVM error or size violation); connection stays up so
   the client can read the reason. */
static size_t Dashboard_BuildFwErrJson(void)
{
    const char body[] = "{\"staged\":false,\"err\":\"flash\"}";
    memcpy(g_scratch, body, sizeof(body) - 1);
    return sizeof(body) - 1;
}

static void Dashboard_StartSegment(DashSegment seg);   /* defined below */

/* --------------------------------------------------------------------------
   OTA upload state machine. Called from Dashboard_Tasks() while the
   firmware-upload connection is open. Returns true once the upload is
   finished (acked and queued for send) or aborted.
   -------------------------------------------------------------------------- */
static void Dashboard_FwAbort(void)
{
    g_fwState    = DASH_FW_IDLE;
    g_fwSize     = 0U;
    g_fwReceived = 0U;
    g_fwHdrMatch = 0U;
}

static void Dashboard_FwFinalize(void)
{
    bool ok = NVM_StagingFinish(&g_fwStream);
    uint32_t crc = 0U;

    if (ok && (g_fwReceived > 0U) && (g_fwReceived <= NVM_STG_LENGTH))
    {
#ifdef UNIT_TEST_HOST
        /* Host builds cannot dereference the flash-mapped staging region;
           read the staged bytes back through the RAM flash model. */
        crc = NVM_Crc32(NVM_TestHostPtr(NVM_STG_BASE), g_fwReceived);
#else
        crc = NVM_Crc32((const uint8_t *)NVM_STG_BASE, g_fwReceived);
#endif
        ok = NVM_FlagWrite(g_fwReceived, crc);
    }

    if (ok)
    {
        g_fwAckSize = g_fwReceived;
        g_fwAckCrc  = crc;
        g_jsonBodyBuilder = Dashboard_BuildFwJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
        Main_RequestReset();    /* delayed: response flushes first */
    }
    else
    {
        (void)NVM_FlagClear();
        g_jsonBodyBuilder = Dashboard_BuildFwErrJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    Dashboard_FwAbort();
}

static void Dashboard_FwPump(TCP_SOCKET s)
{
    uint8_t  chunk[128];
    uint16_t n;

    while ((n = TCPIP_TCP_GetIsReady(s)) > 0U)
    {
        if (n > (uint16_t)sizeof(chunk))
        {
            n = (uint16_t)sizeof(chunk);
        }
        n = TCPIP_TCP_ArrayGet(s, chunk, n);
        if (n == 0U)
        {
            break;
        }

        if (g_fwState == DASH_FW_HEADERS)
        {
            /* Scan for the "\r\n\r\n" header terminator byte-by-byte. */
            static const uint8_t term[4] = {'\r', '\n', '\r', '\n'};
            for (uint16_t i = 0U; i < n; i++)
            {
                if (chunk[i] == term[g_fwHdrMatch])
                {
                    g_fwHdrMatch++;
                    if (g_fwHdrMatch == 4U)
                    {
                        g_fwHdrMatch = 0U;
                        g_fwState    = DASH_FW_BODY;
                        /* remainder of this chunk is body */
                        uint16_t bodyLen = (uint16_t)(n - (i + 1U));
                        if (bodyLen > 0U)
                        {
                            (void)NVM_StagingAppend(&g_fwStream, &chunk[i + 1U], bodyLen);
                            g_fwReceived += bodyLen;
                        }
                        break;
                    }
                }
                else
                {
                    g_fwHdrMatch = (chunk[i] == '\r') ? 1U : 0U;
                }
            }
        }
        else if (g_fwState == DASH_FW_BODY)
        {
            if ((g_fwReceived + n) > g_fwSize)
            {
                n = (uint16_t)(g_fwSize - g_fwReceived);   /* clamp overrun */
            }
            if (n > 0U)
            {
                (void)NVM_StagingAppend(&g_fwStream, chunk, n);
                g_fwReceived += n;
            }
        }

        if ((g_fwState == DASH_FW_BODY) && (g_fwReceived >= g_fwSize))
        {
            Dashboard_FwFinalize();
            return;
        }
    }

    /* The whole body can already be complete when it arrived inside the
       initial request read (route-time fast path) — the while loop above
       never runs on an empty RX queue, so check once more here or the
       session would stall in DASH_FW_BODY forever. */
    if ((g_fwState == DASH_FW_BODY) && (g_fwReceived >= g_fwSize))
    {
        Dashboard_FwFinalize();
    }
}

/* Longest suffix of buf (len bytes) that is a proper prefix of "\r\n\r\n"
   — used to seed the rolling header-terminator match when the terminator
   straddles the request-line read. Returns 0..3. */
static uint32_t Dashboard_FwSeedMatch(const char *buf, size_t len)
{
    static const char term[4] = {'\r', '\n', '\r', '\n'};

    for (uint32_t k = 3U; k >= 1U; k--)
    {
        if (len < k)
        {
            continue;
        }
        bool m = true;
        for (uint32_t i = 0U; i < k; i++)
        {
            if ((uint8_t)buf[len - k + i] != (uint8_t)term[i])
            {
                m = false;
                break;
            }
        }
        if (m)
        {
            return k;
        }
    }
    return 0U;
}

/* --------------------------------------------------------------------------
   Apply a simple "?cmd=" action parsed from the request line, if present.
   -------------------------------------------------------------------------- */
static void Dashboard_ApplyCommand(const char *reqLine)
{
    if (strstr(reqLine, "cmd=toggle") != NULL)
    {
        Main_ToggleAllLeds();
    }
    else if (strstr(reqLine, "cmd=mode") != NULL)
    {
        Main_CycleLedMode();
    }
    else if (strstr(reqLine, "cmd=speed") != NULL)
    {
        Main_CycleSpeed();
    }
}

static void Dashboard_ParseUsbFilePath(const char *reqLine)
{
    const char *pathParam;
    size_t src = 0U;
    size_t dst = 0U;

    g_usbFilePath[0] = '\0';

    /* Matches /api/usbfile?path=... and /api/usbfiles?path=... alike. */
    pathParam = strstr(reqLine, "path=");
    if (pathParam == NULL)
    {
        return;
    }
    pathParam += 5U;

    while ((pathParam[src] != '\0') && (pathParam[src] != ' ') &&
           (pathParam[src] != '&') && (dst < USB_STORAGE_PATH_MAX))
    {
        char ch = pathParam[src];

        /* Percent-decode %XX so names with spaces/symbols round-trip. */
        if ((ch == '%') && (pathParam[src + 1U] != '\0') &&
            (pathParam[src + 2U] != '\0') &&
            (pathParam[src + 1U] != ' ') && (pathParam[src + 2U] != ' '))
        {
            char h = pathParam[src + 1U];
            char l = pathParam[src + 2U];
            unsigned int hv = (h >= '0' && h <= '9') ? (unsigned int)(h - '0') :
                 (h >= 'A' && h <= 'F') ? (unsigned int)(h - 'A' + 10) :
                 (h >= 'a' && h <= 'f') ? (unsigned int)(h - 'a' + 10) : 0xFFU;
            unsigned int lv = (l >= '0' && l <= '9') ? (unsigned int)(l - '0') :
                 (l >= 'A' && l <= 'F') ? (unsigned int)(l - 'A' + 10) :
                 (l >= 'a' && l <= 'f') ? (unsigned int)(l - 'a' + 10) : 0xFFU;

            if ((hv <= 0x0FU) && (lv <= 0x0FU))
            {
                ch = (char)((hv << 4) | lv);
                src += 2U;
            }
        }

        g_usbFilePath[dst] = ch;
        dst++;
        src++;
    }
    g_usbFilePath[dst] = '\0';
}

static void Dashboard_ParseUsbDebugStage(const char *reqLine)
{
    const char *stageParam = strstr(reqLine, "stage=");
    int val = 0;

    g_usbDebugStage = 0;
    if (stageParam == NULL)
    {
        return;
    }
    stageParam += 6U;
    while ((*stageParam >= '0') && (*stageParam <= '9'))
    {
        val = (val * 10) + (*stageParam - '0');
        if (val > 9)
        {
            val = 9;  /* clamp; probe only defines 0..2 anyway */
            break;
        }
        stageParam++;
    }
    g_usbDebugStage = val;
}

/* Appends a JSON string literal (with surrounding quotes) for a raw name.
   Escapes '"', '\\' and control chars so FAT/LFN names cannot break JSON. */
static size_t Dashboard_AppendJsonStr(char *dst, size_t dstSize, size_t pos,
                                      const char *src)
{
    size_t i = 0U;

    if (pos + 2U >= dstSize)
    {
        return pos;
    }
    dst[pos++] = '"';
    while ((src[i] != '\0') && (pos + 6U < dstSize))
    {
        unsigned char c = (unsigned char)src[i];
        if ((c == '"') || (c == '\\'))
        {
            dst[pos++] = '\\';
            dst[pos++] = (char)c;
        }
        else if (c < 0x20U)
        {
            pos += (size_t)snprintf(dst + pos, dstSize - pos, "\\u%04x", c);
        }
        else
        {
            dst[pos++] = (char)c;
        }
        i++;
    }
    if (pos + 2U < dstSize)
    {
        dst[pos++] = '"';
    }
    dst[pos] = '\0';
    return pos;
}

/* --------------------------------------------------------------------------
   Point the segment cursor at the start of the given flat-buffer segment.
   Does not handle DASH_SEG_JSON_CONSOLE — see Dashboard_StartConsoleSeg().
   -------------------------------------------------------------------------- */
static void Dashboard_StartSegment(DashSegment seg)
{
    g_dashSeg     = seg;
    g_dashSegSent = 0U;

    switch (seg)
    {
        case DASH_SEG_SHELL:
            g_dashSegData = DASH_SHELL;
            g_dashSegLen  = sizeof(DASH_SHELL) - 1U;
            break;

        case DASH_SEG_JSON_HEAD:
            g_dashSegData = DASH_JSON_HEAD;
            g_dashSegLen  = sizeof(DASH_JSON_HEAD) - 1U;
            break;

        case DASH_SEG_JSON_BODY:
            g_dashSegLen  = g_jsonBodyBuilder();
            g_dashSegData = g_scratch;
            break;

        case DASH_SEG_JSON_FOOT:
            g_dashSegData = DASH_JSON_FOOT;
            g_dashSegLen  = sizeof(DASH_JSON_FOOT) - 1U;
            break;

        case DASH_SEG_CMD_ACK:
            g_dashSegData = DASH_CMD_ACK;
            g_dashSegLen  = sizeof(DASH_CMD_ACK) - 1U;
            break;

        default:
            g_dashSegData = NULL;
            g_dashSegLen  = 0U;
            break;
    }
}

/* Copies the console mirror tail into g_scratch (safe: the JSON_BODY
   segment that also uses g_scratch has already been fully queued to the
   stack by the time this runs) and resets the escaped-streaming cursor. */
static void Dashboard_StartConsoleSeg(void)
{
    g_dashSeg       = DASH_SEG_JSON_CONSOLE;
    g_consoleRawLen = (size_t)Console_MirrorCopy(g_scratch, sizeof(g_scratch));
    g_consoleRawPos = 0U;
}

/* --------------------------------------------------------------------------
   Queue as much of the current flat-buffer segment as the TX window
   currently allows, advancing g_dashSegSent. Safe to call repeatedly
   across main loop iterations. Returns true once fully queued.
   -------------------------------------------------------------------------- */
static bool Dashboard_SendSegment(TCP_SOCKET s)
{
    while (g_dashSegSent < g_dashSegLen)
    {
        uint16_t txReady = TCPIP_TCP_PutIsReady(s);
        if (txReady == 0U)
        {
            break;  /* TX window full — resume on a later call */
        }
        size_t chunk = g_dashSegLen - g_dashSegSent;
        if (chunk > (size_t)txReady)
        {
            chunk = (size_t)txReady;
        }
        uint16_t written = TCPIP_TCP_ArrayPut(s, (const uint8_t *)&g_dashSegData[g_dashSegSent], (uint16_t)chunk);
        if (written == 0U)
        {
            break;
        }
        g_dashSegSent += written;
    }
    (void)TCPIP_TCP_Flush(s);

    return (g_dashSegSent >= g_dashSegLen);
}

/* --------------------------------------------------------------------------
   Stream the raw console tail (g_scratch[0..g_consoleRawLen)) out as a
   JSON string body, escaping as required, one source byte at a time so
   an escape pair is never split across TCP writes. Returns true once the
   whole raw tail has been consumed.
   -------------------------------------------------------------------------- */
static bool Dashboard_SendConsoleEscaped(TCP_SOCKET s)
{
    while (g_consoleRawPos < g_consoleRawLen)
    {
        char c = g_scratch[g_consoleRawPos];

        /* Control characters we don't bother escaping to \uXXXX — drop
           CR (LF alone is enough for the <pre> to show a line break) and
           anything else below 0x20 (rare: null bytes, stray control
           codes from a misbehaving terminal input). NOTE: '\n' must be
           handled BEFORE this drop — it is itself < 0x20 and would
           otherwise be silently discarded instead of escaped to "\n". */
        if (c == '\r')
        {
            g_consoleRawPos++;
            continue;
        }
        if ((c != '\n') && ((unsigned char)c < 0x20))
        {
            g_consoleRawPos++;
            continue;
        }

        char     escaped[2];
        uint16_t escLen;
        if ((c == '"') || (c == '\\'))
        {
            escaped[0] = '\\';
            escaped[1] = c;
            escLen     = 2U;
        }
        else if (c == '\n')
        {
            escaped[0] = '\\';
            escaped[1] = 'n';
            escLen     = 2U;
        }
        else
        {
            escaped[0] = c;
            escLen     = 1U;
        }

        uint16_t txReady = TCPIP_TCP_PutIsReady(s);
        if (txReady < escLen)
        {
            break;  /* not enough room for this (possibly 2-byte) escape — resume later */
        }
        uint16_t written = TCPIP_TCP_ArrayPut(s, (const uint8_t *)escaped, escLen);
        if (written < escLen)
        {
            break;  /* shouldn't happen given the txReady check, but be safe */
        }
        g_consoleRawPos++;
    }
    (void)TCPIP_TCP_Flush(s);

    return (g_consoleRawPos >= g_consoleRawLen);
}

/* --------------------------------------------------------------------------
   Initialize the dashboard module
   -------------------------------------------------------------------------- */
void Dashboard_Initialize(void)
{
    g_dashSocket = INVALID_SOCKET;
    g_dashSeg    = DASH_SEG_NONE;
}

/* --------------------------------------------------------------------------
   Main task — call every iteration from the main loop
   -------------------------------------------------------------------------- */
void Dashboard_Tasks(void)
{
    if (g_dashSocket == INVALID_SOCKET)
    {
        g_dashSocket = TCPIP_TCP_ServerOpen(IP_ADDRESS_TYPE_IPV4, DASHBOARD_PORT, NULL);
        if (g_dashSocket != INVALID_SOCKET)
        {
            uint16_t txSize = DASH_TX_BUFFER_SIZE;
            uint16_t rxSize = DASH_RX_BUFFER_SIZE;
            (void)TCPIP_TCP_OptionsSet(g_dashSocket, TCP_OPTION_TX_BUFF, &txSize);
            (void)TCPIP_TCP_OptionsSet(g_dashSocket, TCP_OPTION_RX_BUFF, &rxSize);
        }
        return;
    }

    /* Self-clearing reset semaphore; nothing to do, socket returns to
       listening state automatically for server sockets. */
    (void)TCPIP_TCP_WasReset(g_dashSocket);

    if (!TCPIP_TCP_IsConnected(g_dashSocket))
    {
        /* Connection gone (client closed, reset, or we haven't accepted
           one yet) — clear any in-progress send state so a stale
           in-flight send doesn't bleed into the next connection. */
        g_dashSeg = DASH_SEG_NONE;
        Dashboard_FwAbort();
        return;
    }

    /* If we're mid-response to the current connection, keep queuing
       whatever fits in the TX window this iteration, then move on to the
       next segment once the current one is fully queued. Don't
       disconnect until the final segment is done — disconnecting early
       is what silently truncated responses before. */
    if (g_dashSeg != DASH_SEG_NONE)
    {
        bool segDone;
        if (g_dashSeg == DASH_SEG_JSON_CONSOLE)
        {
            segDone = Dashboard_SendConsoleEscaped(g_dashSocket);
        }
        else
        {
            segDone = Dashboard_SendSegment(g_dashSocket);
        }

        if (segDone)
        {
            switch (g_dashSeg)
            {
                case DASH_SEG_JSON_HEAD:
                    Dashboard_StartSegment(DASH_SEG_JSON_BODY);
                    break;

                case DASH_SEG_JSON_BODY:
                    if (g_jsonHasConsole)
                    {
                        Dashboard_StartConsoleSeg();
                    }
                    else
                    {
                        /* Non-console builders emit a complete JSON object;
                           DASH_JSON_FOOT exists only to close the open
                           "console":" string on /api/status. Sending it here
                           appended a stray "} and broke JSON.parse. */
                        g_dashSeg = DASH_SEG_NONE;
                        (void)TCPIP_TCP_Disconnect(g_dashSocket);
                    }
                    break;

                case DASH_SEG_JSON_CONSOLE:
                    Dashboard_StartSegment(DASH_SEG_JSON_FOOT);
                    break;

                case DASH_SEG_SHELL:
                case DASH_SEG_JSON_FOOT:
                case DASH_SEG_CMD_ACK:
                default:
                    g_dashSeg = DASH_SEG_NONE;
                    (void)TCPIP_TCP_Disconnect(g_dashSocket);
                    break;
            }
        }
        return;
    }

    /* OTA firmware upload in progress: stream body bytes into the staging
       region. Takes precedence over new request parsing. */
    if (g_fwState != DASH_FW_IDLE)
    {
        Dashboard_FwPump(g_dashSocket);
        return;
    }

    uint16_t rxReady = TCPIP_TCP_GetIsReady(g_dashSocket);
    if (rxReady == 0U)
    {
        return;  /* connected, but the request hasn't arrived yet */
    }

    static char reqBuf[DASH_REQ_BUFFER_SIZE];
    uint16_t toRead = rxReady;
    if (toRead > (uint16_t)(sizeof(reqBuf) - 1U))
    {
        toRead = (uint16_t)(sizeof(reqBuf) - 1U);
    }
    uint16_t n = TCPIP_TCP_ArrayGet(g_dashSocket, (uint8_t *)reqBuf, toRead);
    reqBuf[n] = '\0';

    /* OTA firmware upload route: POST /api/firmware/<byteCount>. The body
       streams right after the HTTP headers, so nothing may be discarded —
       hand off to the FW state machine instead. The already-read bytes
       beyond the request line are scanned for the "\r\n\r\n" terminator
       (and seeded into the rolling match if the terminator straddles). */
    const char *fwPath = strstr(reqBuf, "/api/firmware/");
    if (fwPath != NULL)
    {
        uint32_t declared = 0U;
        const char *pDig  = fwPath + 14U;   /* strlen("/api/firmware/") */
        while ((*pDig >= '0') && (*pDig <= '9'))
        {
            declared = (declared * 10U) + (uint32_t)(*pDig - '0');
            pDig++;
        }

        if ((declared > 0U) && (declared <= NVM_STG_LENGTH))
        {
            const char *lineEnd = strstr(reqBuf, "\r\n");
            const char *rest    = (lineEnd != NULL) ? (lineEnd + 2) : reqBuf;
            size_t      restLen = (size_t)n - (size_t)(rest - reqBuf);
            const char *term    = NULL;

            for (size_t i = 0U; (restLen >= 4U) && (i + 4U <= restLen); i++)
            {
                if (memcmp(rest + i, "\r\n\r\n", 4) == 0)
                {
                    term = rest + i;
                    break;
                }
            }

            NVM_StagingBegin(&g_fwStream);
            g_fwSize     = declared;
            g_fwReceived = 0U;

            if (term != NULL)
            {
                size_t bodyLen = restLen - (size_t)(term - rest) - 4U;
                g_fwState = DASH_FW_BODY;
                if (bodyLen > 0U)
                {
                    (void)NVM_StagingAppend(&g_fwStream, (const uint8_t *)term + 4, (uint32_t)bodyLen);
                    g_fwReceived += (uint32_t)bodyLen;
                }
            }
            else
            {
                g_fwState    = DASH_FW_HEADERS;
                g_fwHdrMatch = Dashboard_FwSeedMatch(rest, restLen);
            }

            Dashboard_FwPump(g_dashSocket);   /* body bytes may already be buffered */
            return;
        }
        /* Invalid declared size: fall through and treat as an unknown route. */
    }

    /* Discard any remaining buffered bytes (request headers/body we don't need) */
    uint16_t remaining = TCPIP_TCP_GetIsReady(g_dashSocket);
    while (remaining > 0U)
    {
        uint8_t discard[64];
        uint16_t chunk = remaining;
        if (chunk > (uint16_t)sizeof(discard))
        {
            chunk = (uint16_t)sizeof(discard);
        }
        (void)TCPIP_TCP_ArrayGet(g_dashSocket, discard, chunk);
        remaining = TCPIP_TCP_GetIsReady(g_dashSocket);
    }

    /* Route on the request line. Order matters: check the specific
       routes before falling back to the SPA shell for everything else
       (including plain "GET / HTTP/1.1").

       RESTful API endpoints (resource-oriented, no console tail):
         GET /api/leds       -> {"mode":"Running","speed":100,"allOn":false}
         GET /api/switches   -> {"sw1":0,"sw2":0,"sw3":0,"resetHoldMs":0,...}
         GET /api/resources  -> {"ramUsed":...,"ramTotal":...,...}
         GET /api/network    -> {"link":1,"ip":"...","uptime":...,"rx":...,"tx":...}
         GET /api/reset      -> {"reset":true}  (triggers a delayed board reset)

       Legacy endpoints (kept for the SPA):
         GET /api/status     -> full status JSON with console tail
         GET /cmd?cmd=...    -> 204 ack (LED control actions) */
    if (strstr(reqBuf, "/api/status") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildJsonBody;
        g_jsonHasConsole  = true;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/leds") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildLedsJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/switches") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildSwitchesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/resources") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildResourcesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/network") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildNetworkJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbstatus") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildUsbStatusJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbfiles") != NULL)
    {
        /* NOTE: must be tested before /api/usbfile — "usbfiles" contains
           "usbfile" as a substring. */
        Dashboard_ParseUsbFilePath(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbFilesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbdebug") != NULL)
    {
        Dashboard_ParseUsbDebugStage(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbDebugJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbfile") != NULL)
    {
        Dashboard_ParseUsbFilePath(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbFileJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/reset") != NULL)
    {
        Main_RequestReset();
        g_jsonBodyBuilder = Dashboard_BuildResetJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "cmd=") != NULL)
    {
        Dashboard_ApplyCommand(reqBuf);
        Dashboard_StartSegment(DASH_SEG_CMD_ACK);
    }
    else
    {
        Dashboard_StartSegment(DASH_SEG_SHELL);
    }
    /* The g_dashSeg branch above takes over from the next call (or
       immediately, if Dashboard_Tasks() is invoked again this same
       iteration) to queue the segment and whatever follows it. */
}
