#include "ui/theme.hpp"

#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

namespace cronk::ui {

namespace {

struct Token {
    const char* name;
    const char* light;
    const char* dark;
};

// Tabla de tokens (documento 006 de PyCronk). El contraste texto/fondo cumple WCAG AA.
constexpr Token kTokens[] = {
    {"window", "#ECECEC", "#1E1E1E"},          {"sidebar", "#E3E3E3", "#262626"},
    {"content", "#F5F5F7", "#232323"},         {"card", "#FFFFFF", "#2C2C2E"},
    {"separator", "#D1D1D6", "#3A3A3C"},       {"border_strong", "#C1C1C6", "#48484A"},
    {"text_primary", "#1D1D1F", "#F5F5F7"},    {"text_secondary", "#626267", "#98989D"},
    {"accent", "#0071E3", "#0071E3"},          {"accent_pressed", "#005BBF", "#005BBF"},
    {"accent_text", "#0066CC", "#409CFF"},     {"on_accent", "#FFFFFF", "#FFFFFF"},
    {"sidebar_selected", "#D0D0D5", "#3A3A3C"}, {"success", "#1E7B34", "#30D158"},
    {"danger", "#D70015", "#FF6961"},          {"success_bg", "#E6F4EA", "#1E3324"},
    {"info_bg", "#E5F0FF", "#1B2B40"},         {"danger_bg", "#FDECEC", "#3A1F1F"},
    {"control_hover", "#F7F7F9", "#333336"},   {"control_pressed", "#E5E5EA", "#3F3F42"},
    {"track", "#E3E3E8", "#3A3A3C"},           {"thumb", "#FFFFFF", "#636366"},
};

// Reglas comunes; los colores vienen de @define-color generados desde la tabla.
constexpr std::string_view kRules = R"css(
window.cronk, window.cronk.background {
  background-color: @window; color: @text_primary;
  font-family: Inter, "Segoe UI", Cantarell, "Noto Sans", sans-serif; font-size: 15px;
}
.cronk label, .cronk image, .cronk text, .cronk textview { color: inherit; text-shadow: none; }
.cronk label:selected, .cronk text selection, .cronk label selection { background-color: @accent; color: @on_accent; }
.cronk .sidebar { background-color: @sidebar; border-right: 1px solid @separator; padding: 14px 10px; }
.cronk .brand { font-size: 20px; font-weight: 700; padding: 4px 8px 2px 8px; }
.cronk .brand-sub { color: @text_secondary; font-size: 13px; padding: 0 8px 12px 8px; }
.cronk .sidebar list { background: none; }
.cronk .sidebar row { border-radius: 6px; padding: 7px 10px; margin: 1px 0; color: @text_primary; background: none; }
.cronk .sidebar row:hover { background-color: @control_pressed; }
.cronk .sidebar row:selected { background-color: @sidebar_selected; color: @text_primary; }
.cronk .sidebar row:selected image { color: @accent_text; }
.cronk .sidebar row:focus-visible { outline: 2px solid @accent; outline-offset: -2px; }
.cronk .content { background-color: @content; }
.cronk .page { padding: 28px 36px 36px 36px; }
.cronk .page-title { font-size: 26px; font-weight: 600; }
.cronk .section-title { font-weight: 600; color: @text_secondary; margin-top: 6px; }
.cronk .dim { color: @text_secondary; }
.cronk .small { font-size: 13px; }
.cronk .strong { font-weight: 600; }
.cronk .ok { color: @success; }
.cronk .err { color: @danger; }
.cronk .accent-text { color: @accent_text; }
.cronk .mono { font-family: "JetBrains Mono", "Cascadia Mono", Consolas, "DejaVu Sans Mono", monospace; font-size: 14px; }
.cronk .card { background-color: @card; border: 1px solid @separator; border-radius: 10px; padding: 16px; }

.cronk button {
  background-image: none; background-color: @card; color: @text_primary;
  border: 1px solid @border_strong; border-radius: 6px; padding: 7px 16px; box-shadow: none; text-shadow: none;
}
.cronk button:hover { background-color: @control_hover; }
.cronk button:active { background-color: @control_pressed; }
.cronk button:disabled { color: @text_secondary; background-color: @content; }
.cronk button:focus-visible { outline: 2px solid @accent; outline-offset: 1px; }
.cronk button.primary { background-color: @accent; color: @on_accent; border-color: @accent; font-weight: 600; }
.cronk button.primary:hover { background-color: @accent; }
.cronk button.primary:active { background-color: @accent_pressed; border-color: @accent_pressed; }
.cronk button.primary:disabled { background-color: @control_pressed; border-color: @border_strong; color: @text_secondary; }
.cronk button.flat { background: none; border-color: transparent; padding: 2px 6px; }
.cronk button.flat:hover { background-color: @control_pressed; }
.cronk button.danger-text { color: @danger; }

.cronk .segmented { background-color: @track; border: 1px solid @separator; border-radius: 8px; padding: 2px; }
.cronk .segmented button { background: none; border: 1px solid transparent; border-radius: 6px; padding: 4px 18px; }
.cronk .segmented button:hover { background-color: @control_pressed; }
.cronk .segmented button:checked { background-color: @thumb; border-color: @border_strong; font-weight: 600; }

.cronk entry, .cronk spinbutton {
  background-color: @card; color: @text_primary; border: 1px solid @border_strong;
  border-radius: 6px; box-shadow: none; min-height: 36px; outline: none;
}
.cronk entry:focus-within { border-color: @accent; box-shadow: inset 0 0 0 1px @accent; }
.cronk .field { background-color: @card; border: 1px solid @border_strong; border-radius: 6px; }
.cronk .field:focus-within { border-color: @accent; box-shadow: inset 0 0 0 1px @accent; }
.cronk .field textview, .cronk .field textview text { background-color: @card; color: @text_primary; }
.cronk dropdown > button { padding: 5px 10px; }
.cronk popover > contents { background-color: @card; color: @text_primary; border: 1px solid @separator; border-radius: 8px; }
.cronk popover row:selected, .cronk popover row:hover { background-color: @control_pressed; border-radius: 4px; }

.cronk .banner { border-radius: 8px; padding: 8px 8px 8px 12px; margin-bottom: 4px; }
.cronk .banner.error { background-color: @danger_bg; color: @danger; }
.cronk .banner.success { background-color: @success_bg; color: @success; }
.cronk .banner.info { background-color: @info_bg; color: @accent_text; }

.cronk button.dropzone {
  border: 2px dashed @border_strong; border-radius: 10px; padding: 30px; background-color: @card;
}
.cronk button.dropzone:hover { border-color: @accent; }
.cronk button.dropzone.active { border-color: @accent; background-color: @info_bg; }

.cronk progressbar trough { background-color: @track; border: none; border-radius: 3px; min-height: 6px; }
.cronk progressbar progress { background-color: @accent; border: none; border-radius: 3px; min-height: 6px; }
.cronk progressbar.ok progress { background-color: @success; }
.cronk progressbar.err progress { background-color: @danger; }

.cronk list.rows { background: none; }
.cronk list.rows > row { padding: 10px 2px; border-bottom: 1px solid @separator; background: none; }
.cronk list.rows > row:last-child { border-bottom: none; }
.cronk list.rows > row:hover, .cronk list.rows > row:selected { background: none; }

.cronk switch { background-color: @track; border: 1px solid @border_strong; border-radius: 14px; }
.cronk switch:checked { background-color: @accent; border-color: @accent; }
.cronk switch > slider { background-color: #FFFFFF; border: 1px solid @border_strong; border-radius: 12px; min-width: 20px; min-height: 20px; box-shadow: none; }

.cronk .step-number { background-color: @accent; color: @on_accent; border-radius: 12px; min-width: 24px; min-height: 24px; font-weight: 700; }
.cronk .value-name { color: @text_secondary; font-size: 13px; }
.cronk .value { background-color: @content; border: 1px solid @separator; border-radius: 6px; padding: 6px 8px; }
.cronk separator { background-color: @separator; min-height: 1px; min-width: 1px; }
)css";

std::string build_css(bool dark) {
    std::string css;
    for (const auto& t : kTokens) {
        css += "@define-color ";
        css += t.name;
        css += ' ';
        css += dark ? t.dark : t.light;
        css += ";\n";
    }
    css += kRules;
    return css;
}

// Nombre del tema GTK del escritorio, leído una sola vez antes de que Cronk lo reemplace.
const std::string& system_theme_name() {
    static const std::string name = [] {
        gchar* n = nullptr;
        g_object_get(gtk_settings_get_default(), "gtk-theme-name", &n, nullptr);
        std::string out = n ? n : "";
        g_free(n);
        return out;
    }();
    return name;
}

}  // namespace

bool Theme::system_prefers_dark() {
#ifdef _WIN32
    DWORD value = 1, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
        return value == 0;
    return false;
#else
    // GNOME y otros escritorios basados en GSettings.
    if (GSettingsSchemaSource* src = g_settings_schema_source_get_default()) {
        if (GSettingsSchema* schema = g_settings_schema_source_lookup(src, "org.gnome.desktop.interface", TRUE)) {
            bool has = g_settings_schema_has_key(schema, "color-scheme");
            g_settings_schema_unref(schema);
            if (has) {
                GSettings* s = g_settings_new("org.gnome.desktop.interface");
                gchar* v = g_settings_get_string(s, "color-scheme");
                bool dark = v && std::string_view(v) == "prefer-dark";
                g_free(v);
                g_object_unref(s);
                if (dark) return true;
            }
        }
    }
    // Tema GTK oscuro (KDE, XFCE...).
    gchar* lower = g_ascii_strdown(system_theme_name().c_str(), -1);
    bool dark = std::string_view(lower).find("dark") != std::string_view::npos;
    g_free(lower);
    return dark;
#endif
}

void Theme::install() {
    (void)system_theme_name();  // guardar el tema del escritorio antes de cambiarlo
    provider_ = gtk_css_provider_new();
    // Por encima de USER: así el tema del sistema no se cuela en la paleta propia de la app.
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider_),
                                               GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
    // Volver a mirar el sistema cada vez que la ventana recupera el foco es barato y funciona igual
    // en Linux y Windows; además se escucha GSettings cuando está disponible.
#ifndef _WIN32
    if (GSettingsSchemaSource* src = g_settings_schema_source_get_default()) {
        if (GSettingsSchema* schema = g_settings_schema_source_lookup(src, "org.gnome.desktop.interface", TRUE)) {
            if (g_settings_schema_has_key(schema, "color-scheme")) {
                GSettings* s = g_settings_new("org.gnome.desktop.interface");
                g_signal_connect_swapped(s, "changed::color-scheme",
                                         G_CALLBACK(+[](Theme* self) { self->apply(); }), this);
                // Se mantiene viva toda la ejecución.
            }
            g_settings_schema_unref(schema);
        }
    }
#endif
    apply();
}

void Theme::set_mode(const std::string& mode) {
    mode_ = mode;
    apply();
}

void Theme::apply() {
    bool dark = mode_ == "oscuro" || (mode_ == "sistema" && system_prefers_dark());
    if (applied_once_ && dark == dark_) return;
    dark_ = dark;
    applied_once_ = true;
    // Que los elementos nativos (menús, diálogos, barras de desplazamiento) usen la variante correcta.
    // Tema base de GTK: así un tema del escritorio no cambia colores, fuentes ni tamaños dentro de la app.
    g_object_set(gtk_settings_get_default(), "gtk-theme-name", dark ? "Default-dark" : "Default",
                 "gtk-application-prefer-dark-theme", dark, nullptr);
    std::string css = build_css(dark);
    gtk_css_provider_load_from_string(provider_, css.c_str());
}

}  // namespace cronk::ui
