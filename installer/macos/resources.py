"""Localized welcome and conclusion pages for Apple's Installer."""
LINKS = [
    ("X", "https://x.com/soffizlly"),
    ("Instagram", "https://www.instagram.com/soffizlly/"),
    ("Youtube", "https://www.youtube.com/@soffizlly"),
    ("Soundcloud", "https://soundcloud.com/soffizlly"),
    ("Spotify", "https://open.spotify.com/artist/4T5Hg4G0zxArjBmiEMnnIX"),
    ("Applemusic", "https://music.apple.com/us/artist/soffizlly/1547096315"),
    ("Discord", "https://discord.gg/Gw8z5PfCfZ"),
]
TEXT = {
    "en": (
        "Welcome to Fruity Wavetable Bundle",
        "This package installs native plugins for FL Studio 2026 on Apple silicon and Intel Macs. Close FL Studio before continuing.",
        "Installation complete",
        "Open FL Studio 2026 to use the installed plugins.",
        "Created by Soffizlly. Soffizlly is not affiliated with Image-Line.",
        "Generator for Patcher", "Effect for Patcher", "Mixer and Patcher effect",
        "Deprecated. For older projects only.",
    ),
    "es": (
        "Bienvenido a Fruity Wavetable Bundle",
        "Este paquete instala plugins nativos para FL Studio 2026 en Mac con Apple silicon o Intel. Cierra FL Studio antes de continuar.",
        "Instalación completada",
        "Abre FL Studio 2026 para usar los plugins instalados.",
        "Creado por Soffizlly. Sin afiliación con Image-Line.",
        "Generador para Patcher", "Efecto para Patcher", "Efecto para el mezclador y Patcher",
        "Obsoleto. Solo para proyectos antiguos.",
    ),
    "ru": (
        "Добро пожаловать в Fruity Wavetable Bundle",
        "Пакет устанавливает плагины для FL Studio 2026 на Mac с Apple silicon или Intel. Закройте FL Studio перед установкой.",
        "Установка завершена",
        "Откройте FL Studio 2026, чтобы использовать установленные плагины.",
        "Автор — Soffizlly. Проект не связан с Image-Line.",
        "Генератор для Patcher", "Эффект для Patcher", "Эффект для микшера и Patcher",
        "Устарел. Только для старых проектов.",
    ),
}


ONLINE = {
    "en": (
        "Choose the plugins to install. Setup downloads the latest release from GitHub. Close FL Studio 2026 before continuing.",
        "The selected plugins are ready in FL Studio 2026. To check for updates, open Fruity Wavetable Bundle Online in Applications.",
    ),
    "es": (
        "Elige los plugins que quieres instalar. El asistente descarga la última versión de GitHub. Cierra FL Studio 2026 antes de continuar.",
        "Los plugins elegidos están listos en FL Studio 2026. Para buscar actualizaciones, abre Fruity Wavetable Bundle Online en Aplicaciones.",
    ),
    "ru": (
        "Выберите плагины для установки. Мастер загрузит последнюю версию с GitHub. Закройте FL Studio 2026 перед установкой.",
        "Выбранные плагины готовы к работе в FL Studio 2026. Для обновления откройте Fruity Wavetable Bundle Online в папке «Программы».",
    ),
}


def resources(directory, version, online=False):
    follow = {"en": "Follow Soffizlly", "es": "Sigue a Soffizlly", "ru": "Подписаться на Soffizlly"}
    labels = {"Applemusic": "Apple Music", "Soundcloud": "SoundCloud", "Youtube": "YouTube"}
    for language, copy in TEXT.items():
        folder = directory / (language + ".lproj")
        folder.mkdir(parents=True)
        welcome, intro, done, finish, credit, generator, effect, mixer, legacy = copy
        if online:
            intro, finish = ONLINE[language]
        descriptions = dict(wavetable=generator, warp=effect, unison=effect, dynamics=mixer, legacy=legacy)
        (folder / "Localizable.strings").write_text(
            "".join(f'"{key}" = "{value}";\n' for key, value in descriptions.items()), encoding="utf-16")
        links = []
        for name, url in LINKS:
            label = labels.get(name, name)
            links.append(f'<a href="{url}">{label}</a>')
        for page, title, text in (("Welcome", welcome, intro), ("Conclusion", done, finish)):
            social = ""
            if page == "Conclusion":
                first = " &nbsp; ".join(links[:4])
                second = " &nbsp; ".join(links[4:])
                social = f'<p><b>{follow[language]}</b></p><p>{first}</p><p>{second}</p>'
            version_line = "" if online else f"<p>v{version}</p>"
            html = (f'<!doctype html><html lang="{language}"><head><meta charset="utf-8"></head>'
                    f'<body style="font:14px -apple-system,sans-serif"><h2>{title}</h2>'
                    f'{version_line}<p>{text}</p><p>{credit}</p>{social}</body></html>')
            (folder / (page + ".html")).write_text(html, encoding="utf-8")
