###########################################################################################################
# Automatically called by PlatformIO during the build process (as a pre-action script).
# Converts standalone HTML/CSS/JS files in firmware/web/ into firmware/include/web_assets.h
# so pages can be edited and previewed locally while still being compiled into firmware flash.
#
# You do NOT need to run it manually.
###########################################################################################################
import hashlib
import os
import re

WEB_DIR = "firmware/web"
HEADER_FILE = "firmware/include/web_assets.h"
RAW_DELIM = "WEBASSET"


def read_text(filename):
    path = os.path.join(WEB_DIR, filename)
    with open(path, "r", encoding="utf-8") as f:
        return f.read().replace("\r\n", "\n")


def minify_lines(text):
    # Trim leading/trailing whitespace per line and drop blank lines to save flash
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    return "\n".join(lines)


def make_const(name, content):
    assert f"){RAW_DELIM}\"" not in content, f"Delimiter collision in {name}"
    return f'static const char {name}[] = R"{RAW_DELIM}({content}){RAW_DELIM}";\n'


def action():
    common_css = minify_lines(read_text("common.css"))
    nav_items = [
        ("/", "Home"),
        ("/buttons", "Controls"),
        ("/param", "Setup"),
        ("/diagnostics", "Status"),
        ("/logs", "Logs"),
        ("/backup", "Backup"),
        ("/browse", "Files"),
    ]

    def build_nav_html(active_path):
        links = []
        for href, label in nav_items:
            cls = " class='active'" if href == active_path else ""
            links.append(f"<a href='{href}'{cls}>{label}</a>")
        return "<nav class='topnav'>" + "".join(links) + "</nav>"

    nav_js_items = ",".join([f"['{h}','{l}']" for h, l in nav_items])

    wm_head_script = (
        "<script>"
        "document.addEventListener('DOMContentLoaded',function(){"
        "var n=document.createElement('nav');n.className='topnav';"
        "var p=location.pathname;"
        "var items=[" + nav_js_items + "];"
        "for(var i=0;i<items.length;i++){"
        "var a=document.createElement('a');a.href=items[i][0];a.textContent=items[i][1];"
        "if(p===items[i][0]||(p==='/paramsave'&&items[i][0]==='/param'))a.className='active';"
        "n.appendChild(a);"
        "}"
        "var w=document.querySelector('.wrap')||document.body;"
        "w.insertBefore(n,w.firstChild);"
        "if(/wifimanager/i.test(document.title))document.title=document.title.replace(/wifimanager/gi,'Info Orbs');"
        "var h1=document.querySelector('h1');"
        "if(h1&&/wifimanager/i.test(h1.textContent))h1.textContent=h1.textContent.replace(/wifimanager/gi,'Info Orbs');"
        "});"
        "function portalLogout(){"
        "fetch('/logout',{headers:{'Authorization':'Basic '+btoa('__logout__:__logout__')},cache:'no-store'})"
        ".catch(function(){}).finally(function(){"
        "document.body.innerHTML='<div class=\"wrap\"><h1>Info Orbs</h1><div class=\"msg\">"
        "<p>You have been logged out.</p>"
        "<form action=\"/\" method=\"get\"><button>Log In Again</button></form>"
        "</div></div>';"
        "});"
        "}"
        "if(location.pathname==='/'){"
        "document.addEventListener('DOMContentLoaded',function(){"
        "var busy=false;"
        "function refreshHome(){"
        "if(busy||document.visibilityState==='hidden')return;"
        "busy=true;"
        "fetch('/diagnostics.json',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){"
        "var hd=document.getElementById('homeDash');"
        "if(hd&&d){"
        "var u=d.uptime_s||0,h=Math.floor(u/3600),m=Math.floor((u%3600)/60);"
        "var hp=d.heap&&d.heap.total?Math.round(d.heap.free*100/d.heap.total):0;"
        "var cp=d.cpu?(d.cpu.total+'% CPU · '):'';"
        "var esc=function(s){return String(s==null?'':s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/\"/g,'&quot;').replace(/'/g,'&#39;');};"
        "hd.innerHTML='<div class=\"hgrid\">"
        "<div class=\"htile\"><div class=\"hlbl\">Active Widget</div><div class=\"hval\">'+esc(d.display?d.display.active_widget:'-')+'</div><div class=\"hsub\">'+(d.display&&d.display.widget_locked?'Pinned (Locked)':'Auto-Rotate')+'</div></div>"
        "<div class=\"htile\"><div class=\"hlbl\">Local Time</div><div class=\"hval\">'+esc(d.time?d.time.local:'-')+'</div><div class=\"hsub\">'+esc(d.time?d.time.tz_location:'')+'</div></div>"
        "<div class=\"htile\"><div class=\"hlbl\">WiFi Signal</div><div class=\"hval\">'+esc(d.wifi?d.wifi.rssi+' dBm':'-')+'</div><div class=\"hsub\">'+esc(d.wifi?d.wifi.ssid+' · '+d.wifi.ip:'')+'</div></div>"
        "<div class=\"htile\"><div class=\"hlbl\">System</div><div class=\"hval\">'+h+'h '+m+'m</div><div class=\"hsub\">'+esc(cp+hp+'% heap · '+d.version)+'</div></div>"
        "</div><div class=\"sys-hdr\">Device Actions</div>';"
        "}"
        "var w=document.getElementById('logoutWrap');"
        "if(w&&d&&d.portal_auth)w.style.display='block';"
        "}).catch(function(){}).finally(function(){busy=false;});"
        "}"
        "refreshHome();"
        "setInterval(refreshHome,3000);"
        "document.addEventListener('visibilitychange',function(){if(document.visibilityState==='visible')refreshHome();});"
        "});"
        "}"
        "if(location.pathname==='/paramsave'){"
        "document.addEventListener('DOMContentLoaded',function(){"
        "var m=document.querySelector('.msg');"
        "var s=document.createElement('p');"
        "s.style.cssText='margin:10px 0 0;font-size:13px;color:#8b949e;';"
        "s.textContent='Reloading...';"
        "if(m)m.appendChild(s);"
        "function poll(){"
        "fetch('/',{cache:'no-store'})"
        ".then(function(){location.replace('/param');})"
        ".catch(function(){s.textContent='Device restarting, waiting for reconnect...';setTimeout(poll,1500);});"
        "}"
        "setTimeout(poll,1500);"
        "});"
        "}"
        "</script>"
    )
    pwa_head_tags = (
        "<link rel='manifest' href='/manifest.json'>"
        "<link rel='icon' type='image/svg+xml' href='/icon.svg'>"
        "<link rel='apple-touch-icon' href='/icon.svg'>"
        "<meta name='theme-color' content='#0d1117'>"
        "<meta name='apple-mobile-web-app-capable' content='yes'>"
        "<meta name='apple-mobile-web-app-status-bar-style' content='black-translucent'>"
        "<meta name='apple-mobile-web-app-title' content='Info Orbs'>"
    )
    pwa_manifest = (
        '{"name":"Info Orbs","short_name":"Info Orbs","start_url":"/","display":"standalone",'
        '"background_color":"#0d1117","theme_color":"#0d1117",'
        '"icons":[{"src":"/icon.svg","sizes":"any","type":"image/svg+xml","purpose":"any maskable"}]}'
    )
    pwa_icon_svg = (
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 192 192'>"
        "<rect width='192' height='192' rx='40' fill='#0d1117'/>"
        "<rect x='14' y='66' width='164' height='60' rx='30' fill='#161b22' stroke='#29313d' stroke-width='3'/>"
        "<circle cx='38' cy='96' r='13' fill='#ff5232'/>"
        "<circle cx='67' cy='96' r='13' fill='#ffb400'/>"
        "<circle cx='96' cy='96' r='15' fill='#1fa3ec'/>"
        "<circle cx='125' cy='96' r='13' fill='#20d573'/>"
        "<circle cx='154' cy='96' r='13' fill='#3892ff'/>"
        "</svg>"
    )
    wm_head_css = pwa_head_tags + "<style>\n" + minify_lines(read_text("wm_head.css")) + "\n</style>" + wm_head_script
    param_css_raw = minify_lines(read_text("param.css"))
    param_js_raw = minify_lines(read_text("param.js"))
    css_hash = hashlib.sha256(param_css_raw.encode("utf-8")).hexdigest()[:8]
    js_hash = hashlib.sha256(param_js_raw.encode("utf-8")).hexdigest()[:8]

    inline_common_tag = "<style>\n" + common_css + "\n</style>"
    link_re = re.compile(r'<link\s+rel=["\']stylesheet["\']\s+href=["\']common\.css["\']\s*/?>', re.IGNORECASE)
    head_close_re = re.compile(r'</head>', re.IGNORECASE)
    body_re = re.compile(r'<body>', re.IGNORECASE)

    pages = [
        ("WEB_HTML_STATUS", "status.html", "/diagnostics"),
        ("WEB_HTML_CONTROLS", "controls.html", "/buttons"),
        ("WEB_HTML_LOGS", "logs.html", "/logs"),
        ("WEB_HTML_BACKUP", "backup.html", "/backup"),
        ("WEB_HTML_BROWSE", "browse.html", "/browse"),
    ]

    parts = [
        "// AUTO-GENERATED by scripts/generate_web_assets.py from firmware/web/ -- DO NOT EDIT\n",
        "#ifndef WEB_ASSETS_H\n",
        "#define WEB_ASSETS_H\n\n",
        make_const("WEBPORTAL_WM_HEAD_STYLE", wm_head_css),
        make_const("WEBPORTAL_PARAM_STYLE", f"<link rel='stylesheet' href='/param.css?v={css_hash}'>"),
        make_const("WEBPORTAL_PARAM_SCRIPT", f"<script src='/param.js?v={js_hash}' defer></script>"),
        make_const("WEB_CSS_PARAM", param_css_raw),
        make_const("WEB_JS_PARAM", param_js_raw),
        make_const("WEB_PWA_MANIFEST", pwa_manifest),
        make_const("WEB_PWA_ICON_SVG", pwa_icon_svg),
        "\n",
    ]

    for const_name, fname, route in pages:
        html = read_text(fname)
        html = link_re.sub(lambda _: inline_common_tag, html)
        html = head_close_re.sub(lambda _: pwa_head_tags + "\n</head>", html, count=1)
        nav_html = build_nav_html(route)
        html = body_re.sub(lambda _: "<body>\n" + nav_html, html, count=1)
        html = minify_lines(html)
        parts.append(make_const(const_name, html))

    parts.append("\n#endif // WEB_ASSETS_H\n")
    output = "".join(parts)

    os.makedirs(os.path.dirname(HEADER_FILE), exist_ok=True)
    if os.path.exists(HEADER_FILE):
        with open(HEADER_FILE, "r", encoding="utf-8") as f:
            if f.read() == output:
                return

    with open(HEADER_FILE, "w", encoding="utf-8", newline="\n") as f:
        f.write(output)
    print(f"Generated {HEADER_FILE} from {WEB_DIR}/ ({len(output)} bytes)")


action()
