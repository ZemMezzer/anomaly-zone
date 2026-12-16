# Zone OS application guide

The shell runs inside the xrRazom PDA. Anomaly discovers Lua modules in `gamedata/scripts` and calls their `on_game_start` functions. Add a file with a unique lowercase name, for example `my_field_notes.script`. Keep the script ASCII and put translated text in XML.

## First application

```lua
local function draw(w)
    local tr = game.translate_string
    w:text(tr("st_my_notes_intro"), 24, 18, 710, 46, "heading")
    w:button(tr("st_zdesk_map"), 24, 82, 200, 52, function(win)
        win:open("map")
    end)
end

function on_game_start()
    local ok, reason = zos.register({
        id = "my_field_notes",
        name = "st_my_notes_title",
        icon = 7,
        draw = draw
    })
    if not ok then printf("! [Notes] %s", reason) end
end
```

Add `gamedata/configs/text/eng/st_my_notes.xml` with these contents. Provide matching keys for `rus` and `ukr` and encode each file as Windows-1251.

```xml
<?xml version="1.0" encoding="windows-1251"?>
<string_table>
    <string id="st_my_notes_title"><text>Field notes</text></string>
    <string id="st_my_notes_intro"><text>Reconnaissance log</text></string>
</string_table>
```

Restart the game and open Start > Programs. The desktop automatically arranges the installed built-in shortcuts. Both views of Programs add pages automatically. No edits to the shell, the X-Ray tab registry or the shared texture atlas are needed.

## Registration

Use a stable unique ID starting with a lowercase letter, followed by lowercase letters, numbers or underscores. Registration returns `true` or `false, reason`. Choose an existing texture ID from a loaded texture descriptor or a built-in icon number.

| Number | Icon | Number | Icon |
|---|---|---|---|
| 1 | Map | 7 | Encyclopedia |
| 2 | Tasks | 8 | Radio |
| 3 | Mail | 9 | Factions |
| 4 | Contacts | 10 | Settings |
| 5 | News | 11 | Folder |
| 6 | Ranking | | |

Keep registration independent of the actor and menu. The engine can load modules in either order. All applications share the game Lua environment. Only install trusted code. Lua callback failures are logged under `[ZoneOS]`. An invalid game asset or a native engine failure can still close the game.

## Session callbacks

| Field | When it runs |
|---|---|
| `onCreate(w)` | First launch of a session |
| `onOpen(w, payload)` | Each launch, including resume |
| `draw(w)` | Required. Draw the complete current view. The controls are reused on each redraw. |
| `onUpdate(w, now)` | Active view, outside a modal dialog. Return true to redraw. Time is in milliseconds. |
| `onEvent(w, event, payload)` | A broadcast to open and suspended sessions. Return true to request a redraw. |
| `onHide(w)` | Leaving the app or hiding the PDA |
| `onClose(w)` | Session ends via X, explicit close, save loading or failure |

Switching through Programs or Start suspends the session. Opening the app again restores `w.state`. X discards that session. Keep persistent plain values in `w.data` under your app ID. The game saves these under `zone_desktop.apps` alongside the original mail and settings keys. Use short strings, numbers, booleans and plain tables with string or number keys. Keep data small and acyclic. Loading a save resets sessions. App data survives removal and reinstallation of a module.

## Window API

The client area is 764 by 614 logical units below the title bar. Coordinates start at the top left. The shell supplies the background, theme, title, navigation and input. Pass translated strings to drawing calls. Use callbacks for state changes. Never retain a pooled engine widget.

| Call | Purpose |
|---|---|
| `w:text(s,x,y,width,height,style,color)` | Single line. Styles are `label`, `heading` and `center`. Color defaults to dark ink. |
| `w:accent()` | Current theme color |
| `w:icon(icon,x,y,size)` | Built-in number or texture ID |
| `w:button(s,x,y,width,height,fn)` | Themed button calling `fn(w)` |
| `w:toggle(s,y,value,fn)` | Full-width 60-unit row calling `fn(w,newValue)` |
| `w:list(rows,fn)` | Full-page list of strings. Nine rows per page. Calls `fn(w,index)` with a one-based index. |
| `w:confirm(questionKey,detail,fn)` | From a click handler, open Apply/Cancel. Supply the question localization key and a display string. Only Apply calls `fn(w)`. |
| `w:refresh()` | Request a redraw on the next foreground update |
| `w:open(id,payload)` | Queue navigation with optional data |
| `w:close()` | Queue close and return home |

A page has room for 22 hit targets, 88 tiles, 31 labels, 18 headings and 32 centered strings. The shell reserves separate drawing space for modal dialogs. Each button uses two tiles and one centered string.

## Services

- `zos.open(id,payload)` returns whether navigation was queued on the visible PDA. The last request in a frame wins. The stock destinations are `map`, `tasks`, `mail`, `contacts`, `news`, `rank`, `book`, `radio`, `browser`, `settings` and `programs`.
- `zos.list()` returns Programs entries. Treat their descriptors as read-only. Use `zos.title(id)` to get the localized name.
- `zos.notify(subject,body)` posts a local system notification to News. NPC letters and radio chatter share an 80-entry inbox.
- `zos.emit(event,payload)` sends an event to existing sessions. Use names specific to your add-on. Suspended handlers can update data. Draw only in the active view. For work before first launch, register an Anomaly callback in your module and forward events when appropriate.

## Source layout

`zone_desktop.script` owns game callbacks and the shared toolbar. `zos.script` owns registration and sessions. The window, controls, theme, storage and notifications modules are shared by applications. `zos_app_*.script` contains built-in apps. Mail and Tasks share `zos_reader.script`. `zos_native.script` adapts existing game windows, including the map and statistics. The shell uses the existing xrRazom dynamic tab support.

## Runtime packages

The **Programs > Manage** command and **Settings > System > Installed apps** open the uninstaller. In **Browser**, open **zone.ua > Downloads**. A download confirms and enables a locally registered app. The displayed `.exe` name has no filesystem or network behavior.

- `zos.packages()` lists all optional packages, including absent ones. Use `zos.is_installed(id)` to query availability. `zos.get(id)`, `zos.list()` and `zos.open(id)` only expose installed apps.
- `zos.install(id)` and `zos.uninstall(id)` return true on a state change. System apps, including the browser, cannot be removed. Installation closes no other apps. Removal closes the target session but keeps saved app data.
- Map, Journal, Encyclopedia, Ranking, News and Radio start installed. State is stored per save in `zone_desktop.installed`. Removing News hides the HUD news rows. Journal keeps the app ID `tasks` for existing saves. Its Tasks and Dialogues tabs read the active tasks and original conversation history. Task tracking does not launch the map.
- For a new optional app, add `downloadable=true` to its registration. Its filename is the application ID plus `.exe`. Set `default_installed=true` to ship it installed. The prefix `web_` is reserved for browser actions.

## Local sites

Register a page during `on_game_start`. Use lowercase ASCII addresses and translated string IDs. Search indexes the title, summary, address and optional keywords, as well as package names on the downloads page. The top address bar opens exact addresses. A Wooble search always returns a list, one result per host with a link to its best matching subpage. An empty search lists every site. Register the root page and any additional paths on the same host. Bookmarks are stored in the browser's app data. Navigation history is session-only.

```lua
zos_web.register({
    url="field.ua",
    title="st_field_title",
    summary="st_field_intro",
    keywords="st_field_tags",
    paragraphs={"st_field_one","st_field_two"},
    links={"zone.ua","zone.ua/downloads"}
})
```

The basic page template displays up to three short paragraphs and three links. An optional `icon` is a texture ID or a built-in icon number. Supply English, Russian and Ukrainian text for each ID. Keep summaries short enough for two lines and paragraphs within three lines.
