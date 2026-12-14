# Using MQTT Widget

To enable `MQTTWidget` in your setup, configure the broker connection and publish a setup JSON payload to the setup topic.

## Step 1: Configure MQTT Connection

Add the following to your `firmware/config/config.h` file (or configure the same settings at runtime in the Info Orbs web portal):

```c
#define INCLUDE_MQTT WIDGET_ON
#define MQTT_WIDGET_HOST "192.168.3.40"           // MQTT broker host
#define MQTT_WIDGET_PORT 1883                     // MQTT broker port
#define MQTT_SETUP_TOPIC "info-orbs/setup/orbs"   // Setup topic
#define MQTT_WIDGET_USER "user"                   // Leave empty if authentication is not required
#define MQTT_WIDGET_PASS "pass"                   // Leave empty if authentication is not required
```

## Step 2: Publish the Setup Topic

Publish a JSON configuration to your `MQTT_SETUP_TOPIC` (recommended with the MQTT **retain** flag enabled so the orbs populate automatically on reboot or reconnect). The MQTT packet buffer supports payloads up to **4096 bytes**.

All text is rendered with `Align::MiddleCenter` on each 240x240 display, so `x = 120` centers text horizontally.

```json
{
  "buttontopic": "info-orbs/button",
  "orbs": [
    {
      "orbid": 0,
      "orbdesc": "House battery",
      "orb-bg": "TFT_SILVER",
      "orb-textcol": "TFT_BLACK",
      "topicsrc": "hamqtt/sensor/solis_battery_soc/state",
      "xpostxt": 120,
      "ypostxt": 84,
      "xposval": 120,
      "yposval": 140,
      "orbdescsize": 20,
      "orbsize": 36,
      "orbvalunit": "%"
    },
    {
      "orbid": 1,
      "orbdesc": "Solar yield",
      "orb-bg": "TFT_BLACK",
      "orb-textcol": "TFT_WHITE",
      "orb-desccol": "TFT_LIGHTGREY",
      "topicsrc": "hamqtt/sensor/solis_power_generation_today/state",
      "xpostxt": 120,
      "ypostxt": 68,
      "xposval": 120,
      "yposval": 124,
      "xpossub": 120,
      "ypossub": 176,
      "orbdescsize": 20,
      "orbsize": 36,
      "orbsubsize": 18,
      "orbsub": "today",
      "orb-subcol": "TFT_SILVER",
      "orbvalunit": " kWh"
    },
    {
      "orbid": 2,
      "orbdesc": "PV Solar Today",
      "orb-bg": "TFT_BLUE",
      "orb-textcol": "TFT_WHITE",
      "topicsrc": "hamqtt/sensor/solcast_pv_forecast_forecast_today/state",
      "xpostxt": 120,
      "ypostxt": 84,
      "xposval": 120,
      "yposval": 140,
      "orbdescsize": 20,
      "orbsize": 34,
      "orbvalunit": " kWh"
    },
    {
      "orbid": 3,
      "orbdesc": "PV Solar Today+",
      "orb-bg": "TFT_BLUE",
      "orb-textcol": "TFT_WHITE",
      "topicsrc": "hamqtt/sensor/solcast_pv_forecast_forecast_tomorrow/state",
      "xpostxt": 120,
      "ypostxt": 84,
      "xposval": 120,
      "yposval": 140,
      "orbdescsize": 20,
      "orbsize": 34,
      "orbvalunit": " kWh"
    },
    {
      "orbid": 4,
      "orbdesc": "Garage temp",
      "orb-bg": "#102030",
      "orb-textcol": "TFT_CYAN",
      "orb-desccol": "TFT_LIGHTGREY",
      "topicsrc": "zigbee2mqtt/Garage Temp2",
      "xpostxt": 120,
      "ypostxt": 84,
      "xposval": 120,
      "yposval": 140,
      "orbdescsize": 20,
      "orbsize": 36,
      "orbvalunit": "°C",
      "jsonfield": "temperature"
    }
  ]
}
```

### Setup JSON Fields

#### Top-Level Fields

| Field          | Required | Description                                                                                                                |
|----------------|----------|----------------------------------------------------------------------------------------------------------------------------|
| `orbs`         | Yes      | Array of orb configuration objects (up to 5 orbs, `orbid` `0` through `4`).                                                |
| `buttontopic`  | No       | Optional MQTT topic where button press events are published while `MQTTWidget` is active.                                  |
| `buttonlabels` | No       | Optional map of button slot (`"middle.short"`, `"left.medium"`, etc.) to WebPortal Controls label (alias: `buttonLabels`). |

#### Per-Orb Fields (`orbs[]`)

| Field         | Required | Default                 | Description                                                                          |
|---------------|----------|-------------------------|--------------------------------------------------------------------------------------|
| `orbid`       | Yes      | -                       | Screen index (`0` to `4`).                                                           |
| `topicsrc`    | No       | `""`                    | Exact MQTT topic to subscribe to for data updates (wildcards are not matched).       |
| `jsonfield`   | No       | `""`                    | Dotted/indexed JSON path to extract from `topicsrc`. Omit to use the raw payload.    |
| `orbdesc`     | No       | `""`                    | Top label/title text.                                                                |
| `orbvalunit`  | No       | `""`                    | Unit suffix appended directly to the value (include a leading space if desired).     |
| `orbsub`      | No       | `""`                    | Optional 3rd-line subtitle text.                                                     |
| `val`         | No       | `""`                    | Optional initial value (alias: `orbval`) so setup updates draw once without waiting. |
| `orb-bg`      | No       | `"TFT_BLACK"`           | Background color (`TFT_*` name or `#RRGGBB` hex).                                    |
| `orb-textcol` | No       | `"TFT_WHITE"`           | Main value text color (`TFT_*` name or `#RRGGBB` hex).                               |
| `orb-desccol` | No       | `orb-textcol`           | Optional label text color (`TFT_*` name or `#RRGGBB` hex).                           |
| `orb-subcol`  | No       | `orb-textcol`           | Optional subtitle text color (`TFT_*` name or `#RRGGBB` hex).                        |
| `orbsize`     | No       | `24`                    | Main value font size (`6` to `200`).                                                 |
| `orbdescsize` | No       | `orbsize`               | Optional label font size (`6` to `200`).                                             |
| `orbsubsize`  | No       | `max(6, orbdescsize-2)` | Optional subtitle font size (`6` to `200`).                                          |
| `xpostxt`     | No       | `120`                   | Label X coordinate (centered).                                                       |
| `ypostxt`     | No       | `88`                    | Label Y coordinate (centered).                                                       |
| `xposval`     | No       | `120`                   | Value X coordinate (centered).                                                       |
| `yposval`     | No       | `145`                   | Value Y coordinate (centered).                                                       |
| `xpossub`     | No       | `xposval`               | Subtitle X coordinate (centered).                                                    |
| `ypossub`     | No       | `yposval + 44`          | Subtitle Y coordinate (centered).                                                    |

## Extracting Values With `jsonfield`

Multiple orbs can share the same `topicsrc` and extract different fields from one JSON payload. The JSON is parsed once per incoming message and shared subscriptions are automatically deduplicated.

### Scalar Extraction Examples

Example 1 payload:

```json
{
  "battery": 100,
  "humidity": 56.7,
  "linkquality": 69,
  "temperature": 17.8
}
```

To extract `temperature`, use: `"jsonfield": "temperature"`.

Example 2 payload:

```json
{
  "brightness": 132,
  "linkquality": 140,
  "update": {
    "state": "idle"
  }
}
```

To extract `state`, use: `"jsonfield": "update.state"`.

Example 3 payload:

```json
{
  "power_delivered": [
    {
      "value": 0.321,
      "unit": "kW"
    }
  ]
}
```

To extract `value`, use: `"jsonfield": "power_delivered[0].value"`.

> **Tip:** Numeric floats extracted via `jsonfield` are formatted with 3 decimal places. Publish pre-formatted strings (for example `"72.4"`) when you want custom rounding.

## Rich Per-Orb Data Updates (Flicker-Free Dynamic Colors & Pages)

When `jsonfield` resolves to a JSON **object** instead of a scalar, `MQTTWidget` updates only the fields present in that object—allowing per-orb color alerts, label/subtitle updates, or full page switches without re-publishing `MQTT_SETUP_TOPIC`:

```json
{
  "orb0": {
    "desc": "GARAGE",
    "val": "OPEN",
    "unit": "",
    "sub": "Door",
    "bg": "TFT_RED",
    "txt": "TFT_WHITE",
    "desccol": "TFT_WHITE",
    "subcol": "TFT_WHITE",
    "valsize": 38
  },
  "orb1": {
    "val": "65.5",
    "sub": "27% RH"
  }
}
```

Supported keys inside a rich per-orb object (all optional): `val`, `sub`, `desc`, `unit`, `bg`, `txt`, `desccol`, `subcol`, `valsize`, `descsize`, `subsize`, `ypostxt`, `yposval`, `ypossub`, `font`, `icon`, `iconcol`, `page`, `pages`, `img`, `imgurl`, `imgauth`, `imgrefresh`, `imgx`, `imgy`, `imgscale`, `imgcol`, plus the rim gauge, dial, and graph fields below.

When an orb's background color and coordinates are unchanged (and no image is shown), only the changed bands (icon, label, value, subtitle/graph, page dots, or rim) are redrawn with `fillRect`, avoiding full-screen flicker even across page switches. Unchanged orbs are skipped completely.

## Fonts, Icons, Page Dots & Images

| Field         | Values / Type                                   | Default    | Description                                                                                                                                                                                                          |
|---------------|-------------------------------------------------|------------|----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `font`        | `"roboto"`, `"dseg7"`, `"dseg14"`, `"frontier"` | `"roboto"` | Font used for the main value text (labels and subtitles always use Roboto).                                                                                                                                          |
| `icon`        | Built-in icon name or `"none"`                  | `"none"`   | Draws a crisp vector icon centered near the top (`y = 34`): `garage`, `garage_open`, `flame`, `printer`, `temp`, `drop`, `air`/`co2`, `shield`, `sun`, `moon`, `tv`, `server`, `battery`, `lock`, `unlock`, `alert`. |
| `iconcol`     | Color string                                    | `txt`      | Optional color override for the built-in vector icon.                                                                                                                                                                |
| `page`        | `0`..`9`                                        | `-1` (off) | Active page index for the bottom page-indicator dots (`y = 222`).                                                                                                                                                    |
| `pages`       | `0` or `2`..`10`                                | `0` (off)  | Total number of page dots to draw along the bottom edge.                                                                                                                                                             |
| `img`         | LittleFS path (e.g. `"/icon.jpg"`) or `"none"`  | `""`       | Draws a JPEG stored in LittleFS behind any text/overlays.                                                                                                                                                            |
| `imgurl`      | `http://` or `https://` JPEG URL or `"none"`    | `""`       | Asynchronously fetches a JPEG (up to 96 KB) into RAM and draws it on the orb (no LittleFS writes).                                                                                                                   |
| `imgauth`     | String                                          | `""`       | Optional `Authorization` HTTP header for `imgurl` (for example `"Bearer <token>"`).                                                                                                                                  |
| `imgrefresh`  | Seconds (`0` = once per URL)                    | `0`        | Periodic re-fetch interval for live `imgurl` snapshots (for example `10` for a webcam).                                                                                                                              |
| `imgscale`    | `1`, `2`, `4`, or `8`                           | `1`        | JPEG decode downscale factor (`2` = half size, `4` = quarter size, `8` = eighth size).                                                                                                                               |
| `imgx`/`imgy` | Integer                                         | `0`        | Top-left X/Y position for `img` / `imgurl`.                                                                                                                                                                          |
| `imgcol`      | Color string or `"none"`                        | `"none"`   | Optional colorize tint applied to the JPEG.                                                                                                                                                                          |

## Rim Gauge Arcs, Zoned Analog Dials & Sparkline / Bar Graphs

Any orb can display an outer **circular gauge arc**, a **3-zone 270-degree analog dial** (with a bright indicator dot on the rim), and/or a **sparkline / bar chart** in the lower band (replacing the subtitle area while active). All keys work in both `MQTT_SETUP_TOPIC` and rich per-orb `topicsrc` JSON objects:

| Field     | Values / Type                 | Default        | Description                                                                                                                                                           |
|-----------|-------------------------------|----------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `arc`     | `0`..`100` or `-1` / `"none"` | `-1` (off)     | Outer rim gauge percentage (starts at 12 o'clock, sweeps clockwise). Use `-1` or `"none"` to hide.                                                                    |
| `arccol`  | Color string                  | `orb-textcol`  | Foreground color of the filled rim arc.                                                                                                                               |
| `arcbg`   | Color string                  | `#282828`      | Track color for the unfilled portion of the rim arc.                                                                                                                  |
| `dial`    | Object or `false` / `"none"`  | off            | 270-degree 3-zone analog dial (overrides `arc`): `{"min":180,"max":320,"lo":228,"hi":275,"val":248,"col_lo":"TFT_BLUE","col_ok":"TFT_DARKGREEN","col_hi":"TFT_RED"}`. |
| `graph`   | `"none"`, `"line"`, `"bar"`   | `"none"`       | Enables a lower-orb sparkline (`"line"`) or bar chart (`"bar"`).                                                                                                      |
| `gcol`    | Color string                  | `orb-textcol`  | Line/bar color.                                                                                                                                                       |
| `points`  | Number array or `"auto"`      | `"auto"`       | Up to 40 explicit numeric data points. Omit or pass `"auto"` to record a rolling on-device history.                                                                   |
| `gmin`    | Number or `"auto"`            | `"auto"`       | Optional fixed Y-axis minimum.                                                                                                                                        |
| `gmax`    | Number or `"auto"`            | `"auto"`       | Optional fixed Y-axis maximum.                                                                                                                                        |
| `greflo`  | Number or `false`             | off            | Optional lower horizontal dotted reference line (for example a smoker low-temp limit).                                                                                |
| `grefhi`  | Number or `false`             | off            | Optional upper horizontal dotted reference line (for example a smoker high-temp limit).                                                                               |
| `grefcol` | Color string                  | `TFT_DARKGREY` | Color for the horizontal reference lines.                                                                                                                             |

Example rich orb payload combining a zoned analog dial, `dseg7` digits, a vector icon, page dots, and a sparkline:

```json
{
  "orb2": {
    "desc": "Bsmt CO2",
    "val": "940",
    "unit": "",
    "font": "dseg7",
    "icon": "air",
    "page": 0,
    "pages": 5,
    "bg": "TFT_BLACK",
    "txt": "TFT_ORANGE",
    "dial": {
      "min": 400,
      "max": 1600,
      "lo": 800,
      "hi": 1200,
      "val": 940,
      "col_lo": "TFT_DARKGREEN",
      "col_ok": "TFT_ORANGE",
      "col_hi": "TFT_RED"
    },
    "graph": "line",
    "gcol": "TFT_ORANGE",
    "gmin": 400,
    "gmax": 1400,
    "greflo": 800,
    "grefhi": 1200
  }
}
```

When `"points"` is omitted (or `"auto"`), `MQTTWidget` automatically keeps a rolling 40-point history per label (`orbdesc`), sampling whenever the value changes or once per minute when steady, and preserves history across page switches.

## Button Events (`buttontopic`)

When `"buttontopic"` is set in the setup JSON, button presses forwarded to `MQTTWidget` (middle button short/medium/long, and left/right medium/long) publish a JSON message:

```json
{
  "button": "middle",
  "state": "short"
}
```

You can listen for this topic in Home Assistant, Node-RED, or a script to cycle between multiple MQTT dashboard pages or trigger automations.

To customize the labels shown on the WebPortal **Controls** (`/buttons`) page, include an optional `"buttonlabels"` object in the setup JSON:

```json
{
  "buttontopic": "info-orbs/button",
  "buttonlabels": {
    "middle.short": "Next Page",
    "middle.medium": "Refresh",
    "left.medium": "Prev Page"
  }
}
```

## Supported Colors

Any color field accepts either a `#RRGGBB` hex string (for example `"#1A2B3C"`) or one of the built-in `TFT_*` color names (case-insensitive):

`TFT_BLACK`, `TFT_NAVY`, `TFT_DARKGREEN`, `TFT_DARKCYAN`, `TFT_MAROON`, `TFT_PURPLE`, `TFT_OLIVE`, `TFT_LIGHTGREY`, `TFT_DARKGREY`, `TFT_BLUE`, `TFT_GREEN`, `TFT_CYAN`, `TFT_RED`, `TFT_MAGENTA`, `TFT_YELLOW`, `TFT_WHITE`, `TFT_ORANGE`, `TFT_GREENYELLOW`, `TFT_PINK`, `TFT_BROWN`, `TFT_GOLD`, `TFT_SILVER`, `TFT_SKYBLUE`, `TFT_VIOLET`
