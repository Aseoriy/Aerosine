AEROSINE CUSTOM THEMES
======================

THE EASY WAY: Settings > Appearance > Theme Studio, in the menu. Edit This Theme makes your own copy of the theme
you're wearing (a folder here, "My <name>", with a theme.ini and its pictures) and puts it on; then change any colour,
font, picture, sound, corner or size from the menu and see it at once. It's saved a second after each change, Undo and
Redo (Ctrl+Z, Ctrl+Y) go back up to 50 changes, and every row's description names the key it sets, so this file is
easy to read afterwards. Pictures, fonts and sounds: put them in the theme's folder (Open Theme Folder), then pick them.
Export as Workshop Theme writes Aerosine\exports\<name>-1.0.0.zip, ready to upload on kerosene.gg/workshop or to send.
Delete This Theme (0.15.0) deletes the theme you're wearing: press it twice within 4 seconds. There is no undo.

SEE IT FIRST: kerosene.gg/docs/themes/ has a theme playground. Make a theme there, or drop this theme's folder or zip
on "Open your theme": it's drawn with its pictures, GIFs, fonts, particles and sounds, and every line Aerosine would
skip is listed with the reason.

BY HAND: put a theme file (anything.ini) in this folder, open the menu, and pick it in
Settings > Appearance > Theme, under the built-in themes. That's it.
- New files are found every time you open the menu (or use Settings > Appearance > Reload Themes).
- While a theme is selected, saving its file applies the change within a second, so you
  can edit it with the game running.
- Images are PNG, JPG or GIF files in this folder (or a subfolder: banner_image = mytheme\banner.png); BMP works too
  (the Workshop takes PNG, JPG and GIF). A GIF of several frames plays (ViceHook 0.15.0 or later).
- Copy midnight_gold.ini (today's keys) or neon_glass.ini (the style engine's) to start, or import one of them.
  Every key is optional.
- ViceHook.log (in your mods folder; Aerosine's lines start [Aerosine] theme:) says which keys of your theme
  it didn't know, and which values it couldn't read.
- Themes from the Workshop (Main Menu > Workshop) live in Aerosine\workshop\themes and show as "Workshop: name";
  to put yours on the Workshop (kerosene.gg/workshop), see docs/WORKSHOP.md in Aerosine's source.

GENERAL
  name = My Theme             name shown in the menu (default: the file name)
  base = Neon Pink            built-in theme to start from: Vice Violet, Neon Pink, Ocean Cyan,
                              Sunset Drive, Miami Mint, Christmas (brings snow, candy cane)
  accent  = #FF3EA5           main accent (selection, sliders, gradients)
  accent2 = #2EE6FF           second accent (gradients, side bars)

COLOURS  (#RRGGBB, #RRGGBBAA, or r,g,b / r,g,b,a with 0-255)
  banner_top, banner_bottom   banner gradient
  title_bar                   page title bar
  breadcrumb                  path bar under the title
  panel                       behind the rows
  row_stripe                  every other row
  description                 description box
  footer                      key-hints footer
  scrollbar                   scrollbar track
  text, text_selected, text_dim, text_muted, text_shadow
  toggle_on, toggle_off, toggle_track
  badge_exp, badge_na         EXP and N/A badges
  badge_new                   NEW tags and the dots that lead to them (0.11.0; leave it out: the theme's accent)
  selection_color             selected row highlight (default: accent)
  selected_arrow              ">" on the selected submenu row (leave it out: arrow_text, else the accent)
  border_color                frame around the whole menu (needs border_width)
  glow_color                  glow around the whole menu (needs glow_size; its alpha sets the strength)

SIZES  (fractions of the screen, like the defaults below)
  banner_height = 0.088       title_height = 0.036        breadcrumb_height = 0.024
  row_height = 0.0335         footer_row_height = 0.021   padding = 0.012
  text_title = 0.022          text_row = 0.018            text_description = 0.015
  text_small = 0.0135         text_footer = 0.0125
  text_scale = 1.0            multiplies every text size (0.5 - 2)
  size_scale = 1.0            multiplies the banner, bars and rows (0.5 - 2)
  rows_visible = 11           rows shown before scrolling (4 - 20)
  border_width = 0            frame thickness in pixels
  glow_size = 0               glow size in pixels

IMAGES  (PNG, JPG or GIF; every part below takes a picture as <part>_image too)
  logo_image                  replaces the Aerosine logo in the banner (logo_scale = 1.0 sizes it)
  banner_image                stretched over the banner      (banner_image_opacity = 0-1, or 0-100%)
  background_image            stretched behind the rows      (background_image_opacity = 0-1, or 0-100%)
  selection_image             replaces the selected-row highlight (selection_image_opacity = 0-1)
  description_image           stretched over the description box
  footer_image                stretched over the footer

ON / OFF  (1 or 0)
  snow, candy_cane            the Christmas effects (Settings > Appearance > Snow switches the snow on and off);
                              the built-in Christmas theme also has its lights, holly and icicles (Aerosine\xmas)
  row_stripes = 1             every-other-row shading
  banner_lines = 1            the accent lines across the bottom of the banner
  show_site = 1               "kerosene.gg" in the banner
  show_version = 1            version in the banner
  page_title_images = 1       the stylised page-title images (0: plain text titles)
  selection_bar = 1           the accent bar on the left of the selected row

WORKSHOP (0.13.5)
  requires_kerosene = 0.13.5  the oldest Aerosine the theme needs (the Workshop greys it out on older ones; the Theme
                              Studio's Export and kws set it)
  A Workshop theme holds its .ini files (64 KB), pictures (.png, .jpg, .gif: 4096 x 4096, a GIF 120 frames), font files
  (.ttf, .otf: 4 MB) and sounds (.wav, .mp3: 1 MB, 5 seconds): 8 MB and 64 files in all.

STYLE ENGINE (0.13.5): STYLE EVERY PART
=======================================
Every part of the menu takes the same properties. A key is the part's name, then the property:

  select_radius = 8           the selected row, rounded
  footer_top = #101820        the footer, a gradient from this at the top...
  footer_bottom = #000000     ...to this at the bottom
  desc_case = upper           the description in capitals
  crumb_visible = 0           no breadcrumb

A part with none of its keys looks exactly as it does without them, and every key above (banner_top, title_bar,
selection_image...) still works and means what it always did. Where an old key and a new one set the same thing
(breadcrumb and crumb_color, text_row and row_text_size, description_image and desc_image), use either: the new one
wins if a file has both. The new keys don't mind capitals (Select_Radius works).

THE PARTS
  menu          the whole menu: its corners (menu_radius rounds everything in it), its frame (menu_border_*, the
                same as border_color / border_width), its glow (menu_shadow_*, the same as glow_color / glow_size), a
                fill or picture behind every part (menu_color, menu_image), its width (menu_width) and size
                (menu_scale). border_width and glow_size count your screen's pixels, as always; menu_border_width and
                menu_shadow_size, like every new size in pixels, count them as on a 1080p screen
  backdrop      the whole screen behind the menu while it's open: backdrop_color (#00000080 dims the game),
                backdrop_image (a picture or GIF over the screen; backdrop_image_fit = cover keeps its shape),
                backdrop_alpha. Nothing unless the theme gives one.
  banner        the header with the logo              (banner_top, banner_bottom, banner_image, banner_height)
  logo          the logo in the banner: logo_visible, logo_alpha, logo_image_opacity (logo_image, logo_scale)
  title         the page title bar                    (title_bar, title_height, text_title); the title is
                in Pricedown, in white, until title_text, title_text_size or title_font gives it another look
  crumb         the path bar under the title; also spelt breadcrumb_ (breadcrumb, breadcrumb_height)
  panel         behind the rows                       (panel, background_image)
  row           every row: its label (colour, size, font, alignment) and a box behind each row (text, text_row)
  row_alt       every other row                       (row_stripe, row_stripes)
  select        the selected row's highlight and label; also spelt selection_ (selection_color, selection_image,
                text_selected); select_style below gives it a ready-made look
  indicator     the accent bar beside the selected row: indicator_color, indicator_width (pixels), indicator_radius,
                indicator_visible (selection_bar); indicator_side below puts it left, right or both
  heading       rows that only show something (no action): heading_text, a box with heading_color...
  disabled      rows that can't be used (N/A): disabled_text, a box with disabled_color... (text_muted)
  arrow         the < > of lists and sliders and the > of links: arrow_text (every row; else muted, the accent
                when selected), arrow_text_size, arrow_visible
  toggle        a switch's track: toggle_color (its colour when off; toggle_track), toggle_size (its height in
                pixels), toggle_width, toggle_radius (999: a pill), toggle_border_*, toggle_text = none hides ON/OFF
  toggle_on     a switch that's on: toggle_on_color (the knob and the word, and the track tinted with it;
                toggle_on), toggle_on_text (the word only)
  toggle_off    a switch that's off: toggle_off_color, toggle_off_text (toggle_off)
                Pictures: toggle_image over every track (the knob on top); toggle_on_image / toggle_off_image
                the whole switch while it's on / off (no knob drawn over it)
  slider        a slider's track: slider_color, slider_size (its thickness in pixels), slider_width (the slider's
                width in pixels), slider_text (the value), slider_radius (scrollbar's colour by default)
  slider_fill   how far along: slider_fill_color (the accent, dimmer when not selected), _left / _right...
  slider_knob   a knob at the fill's end: none unless the theme gives slider_knob_color, _size or _visible = 1
  list          a list's value: a box behind it (list_color...), list_width (pixels), list_text
  badge         the EXP, N/A and NEW tags: badge_radius (999: pills), badge_color (instead of their tint),
                badge_text, badge_text_size, badge_size (height in pixels), badge_case, badge_visible (badge_exp...)
  scrollbar     the scrollbar's track: scrollbar_color, scrollbar_width (scrollbar)
  thumb         the scrollbar's handle: thumb_color (the accent), thumb_width
  desc          the description box; also spelt description_ (description, description_image, text_description)
  footer        the key hints                         (footer, footer_image, footer_row_height, text_footer)
  search        Search All's text box (its bar is the breadcrumb's: crumb_*)
  notify        Aerosine's notifications: their box, text, font, width (pixels), alignment

THE PROPERTIES  (<part>_<property>; colours as above, or none, accent, accent2, or a $variable)
  _color                      the part's fill, one colour
  _top, _bottom               a gradient from top to bottom (one of them alone: from the part's own colour)
  _left, _right               a gradient from left to right (top / bottom win if a file has both)
  _alpha = 1                  0 to 1 (or 0-100%): everything the part draws, fill, picture and text
  _image                      a picture in the theme's folder, over the fill: any part (the switches, sliders, tags,
                              scrollbar, headings...), a PNG, JPG or GIF. A GIF moves (see animation_fps).
  _image_fit = stretch        stretch, contain (whole picture, its shape kept), cover (fills the box, its shape
                              kept, the rest cut off), tile (repeated at its own size, as on a 1080p screen),
                              left, right, center (the box's height, its shape kept, at that side)
  _image_opacity = 1          0 to 1, or 0-100%
  _radius                     rounded corners in pixels (as on a 1080p screen, so the same on any screen):
                              one number, or four for top left, top right, bottom right, bottom left
                              (select_radius = 8 8 0 0). 999 makes a pill.
  _border_color, _border_width   a border inside the part's edge (the menu's is outside), width in pixels
  _shadow_color, _shadow_size    a soft shadow or glow round the part, size in pixels; its colour's alpha sets the
  _shadow_x, _shadow_y           strength; x and y move it (a drop shadow: menu_shadow_y = 6)
  _margin                     pixels left clear round the part's box inside its place: one number, or two
                              (across, down). row_margin = 6 3 makes the rows cards with gaps between them.
  _text, _text_shadow         the part's text colour, and a shadow one pixel under it (none: no shadow)
  _text_size                  a fraction of the screen's height, like text_row (text_scale multiplies it)
  _scale = 1                  0.25 to 4: the part's text size times this (title_scale = 1.3 makes titles bigger);
                              menu_scale (0.5 to 2): the whole menu, its text, bars and width
  _font                       segoe (the default), impact, bahnschrift (condensed bold), bahnschrift_semi,
                              bahnschrift_light, georgia, pricedown (the game's own font; title only; when
                              it can't be read, the title is in the menu's font), a
                              font file in the theme's folder (myfont.ttf / .otf), or a font installed in Windows by
                              its name (Arial Black). Font files and names need ViceHook 0.15.0 or later (older
                              ones draw Segoe UI); the built-in names work with ViceHook 0.11.0 and later.
                              After a comma, a weight and italic: row_font = georgia, bold / title_font =
                              Title.ttf, black, italic / desc_font = segoe, light. Weights: thin, extralight, light,
                              regular, medium, semibold, bold, extrabold, black, or 100 to 900. They need the newer
                              ViceHook too (older ones draw the font as it comes); Pricedown has none.
  _text_offset                pixels the part's text moves down (negative: up), for a font that sits high or low
  _align                      left, center or right: title, crumb, row (and heading, disabled, select), desc, notify
  _case = normal              normal, upper, lower or title (Every Word Capitalised)
  _height                     a fraction of the screen's height (size_scale multiplies it): banner, title,
                              crumb, row, footer (both hint rows), search (its bar), desc (at least this tall)
  _width                      pixels: indicator, scrollbar, thumb, toggle, slider, list, notify; menu_width a
                              fraction of the screen (up to 1) or pixels
  _size                       pixels: toggle (track height), slider (thickness), slider_knob, badge (height)
  _padding_x                  a fraction of the screen's width: where the text starts (title, crumb, row, desc, notify)
  _padding_y                  a fraction of the screen's height: above and below the description's text
  _visible = 1                0 hides the part (banner, logo, title, crumb, row_alt, select, indicator, desc,
                              footer, panel, arrow, toggle, slider, slider_fill, badge, notify); slider_knob_visible
                              = 1 shows the knob
  Coming next: _image_tint (read now, drawn by a later update: ViceHook can't tint a picture yet).

FOR THE WHOLE THEME
  corner_radius = 0           pixels: the menu's corners and every part that stands on its own (the selected
                              row, the search box, switches, sliders, list boxes, badges, notifications, the
                              scrollbar and its thumb). The bars stacked in the menu (banner, title, breadcrumb,
                              panel, rows, description, footer) and the indicator stay square, since the menu's
                              and the highlight's corners already round them; give one its own _radius to round it.
  select_style = gradient_fade   the selected row's look to start from (select_* keys change it further):
                              gradient_fade (today's), solid, pill (a rounded box inside the row), outline (an edge
                              only), underline (a line under the label), glow (a soft box with a glow round it),
                              image (select_image). pill, outline, underline and glow leave out the side bar.
  indicator_side = left       left, right, both or none
  font                        every part's font: as _font above (with a weight and italic too)
  font_headers                the banner text, titles, path bar and heading rows (Pricedown: the title only)
  font_body                   the rows, their values, lists, switches, sliders and the search box
  font_small                  the description, the key hints, the tags (EXP, NEW) and notifications
                              Who wins: a part's own _font, then its group's font_*, then font. So one font
                              everywhere is font = X; one for headers and one for the rest is font_headers = X +
                              font = Y; any part can still have its own.
  text_align = left           the rows' labels: left, center or right (row_align says the same)
  menu_x, menu_y              where the menu is: a fraction of the screen (0 to 1) or pixels as on a 1080p
                              screen. While the theme is on, they win over Settings > Appearance > Position X / Y
                              (as menu_width wins over Menu Width).
  selection_speed = 0.12      seconds the highlight takes to slide to a new row (0: it jumps)
  open_fade = 0.14            seconds the menu takes to fade in and out (0: at once)

A THEME IN A FOLDER, IMPORT AND $VARIABLES
  - A folder in themes\ with a theme.ini in it is a theme too (themes\My Theme\theme.ini): its pictures, fonts and
    sounds sit beside it, and it's named after its name key, or the folder.
  - import = midnight_gold    start from another theme (its file name, with or without .ini, or a theme folder's
                              name) and change what this file lists. Up to 4 deep; the imported theme's pictures
                              are found in its own folder.
  - $gold = #FFC94A           a variable: anywhere in the theme, accent = $gold, title_text = $gold... (a variable
                              can use another one). ViceHook.log names any $name it can't find.
  - Saving the theme's file, or one it imports, applies it within a second.

SOUNDS (ViceHook 0.14.0 and later)
  sound_nav, sound_select, sound_back, sound_toggle, sound_open, sound_close, sound_error
                              a .wav or .mp3 in the theme's folder for moving (and changing a value), selecting,
                              going back, a switch, opening and closing the menu, and something refused
  sound_volume = 1            0 to 1, times Settings > Appearance > Menu Sounds Volume
  Aerosine's own themes have no sounds; a theme's play while Settings > Appearance > Menu Sounds is on (it is, by
  default). Up to 5 seconds and 1 MB each for the Workshop.

PARTICLES AND ANIMATION
  particles = none            snow, rain, sparks, bubbles, stars, confetti, or image (particle_image)
  particle_area = banner      banner, menu (over the whole menu) or screen (over the screen behind the menu, while
                              the menu is open)
  particle_count = 40         1 to 300 at once
  particle_speed = 1          0.05 to 5, times the kind's own speed
  particle_size               pixels (as on a 1080p screen); none: the kind's own sizes
  particle_color              a colour (none: the kind's own; confetti uses your accents)
  particle_direction = auto   down or up (auto: snow, rain, confetti and pictures fall; sparks and bubbles rise)
  particle_image              a picture in the theme's folder as the particle (a PNG with see-through edges, or a GIF);
                              on its own it makes the particles pictures
  animation_fps = 20          1 to 60: how many times a second particles, snow and GIFs move. Set it and the theme's
                              GIFs step on this clock too; leave it out and ViceHook plays each GIF at its own pace.
  Settings > Appearance > Theme Animations (on) off: no particles, every GIF on its first frame. Snow is the
  Christmas snow's own switch (off by default).
  Examples:  particles = rain + particle_area = screen;   particles = sparks + particle_area = menu + particle_count = 25;
             particle_image = heart.png + particle_direction = up + particle_size = 18

HOW IT'S DRAWN
  - A rounded corner needs ViceHook 0.11.0 or later (Aerosine's zips have it); an older one draws it square.
  - A picture in a rounded box, or cut to its box (cover, tile, or left / right / center wider than the box), is
    cut by ViceHook's mask, whose edge is about 4 pixels soft on a 1080p screen.
  - Everything in a rounded menu follows its corners: bars, lines, stripes, pictures; and the picture card beside
    the menu wears the same corners, frame and glow.
  - ViceHook.log lists unknown keys, values it couldn't read, imports and variables it couldn't find, fonts and
    sounds it couldn't load, and keys a later update draws.

Lines starting with # or ; are comments. Unknown keys are ignored (and listed in ViceHook.log).
