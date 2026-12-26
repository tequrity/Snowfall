<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="uk" sourcelanguage="en">
<context>
    <name>snowfall</name>
    <message>
        <source>Unknown command: %1</source>
        <translation>Невідома команда: %1</translation>
    </message>
    <message>
        <source>Snowfall does not respond. Restart it: snowfall quit, then snowfall on.</source>
        <translation>Снігопад не відповідає. Перезапустіть його: snowfall quit, потім snowfall on.</translation>
    </message>
    <message>
        <source>Snowfall is not running.</source>
        <translation>Снігопад не запущено.</translation>
    </message>
    <message>
        <source>Could not start Snowfall.</source>
        <translation>Не вдалося запустити Снігопад.</translation>
    </message>
    <message>
        <source>KWin does not respond: %1</source>
        <translation>KWin не відповідає: %1</translation>
    </message>
    <message>
        <source>KWin could not load the effect. If it was just installed into your home folder, log out and back in.</source>
        <translation>KWin не зміг завантажити ефект. Якщо його щойно встановлено в домашню теку, вийдіть із сесії та увійдіть знову.</translation>
    </message>
    <message>
        <source>KWin could not load the effect after the restart.</source>
        <translation>KWin не зміг завантажити ефект після перезапуску.</translation>
    </message>
    <message>
        <source>Snowfall %1 — snow on the Windows desktop

Usage:
  snowfall                 start Snowfall (the ❄ icon next to the clock) and open the settings
  snowfall on              turn the snow on (and remember it)
  snowfall off             turn the snow off
  snowfall toggle          on if it is off, off if it is on
  snowfall restart         restart the snow
  snowfall status [--json] show whether it is snowing (exit code 0 — snowing, 1 — not)
  snowfall shake           shake the snow off all windows
  snowfall clear           clear all snow
  snowfall stats           diagnostics as JSON
  snowfall settings        open the settings window
  snowfall quit            close Snowfall (the ❄ icon disappears)
  snowfall help            this help
  snowfall --version       version

Examples:
  snowfall toggle          # the same as clicking ❄
  snowfall status; if ($LASTEXITCODE -eq 0) { &quot;it is snowing&quot; }

Exit codes: 0 — success, 1 — snow is off (status), 2 — error, 64 — unknown command.
Settings are stored in %2.
</source>
        <translation>Снігопад %1 — сніг на робочому столі Windows

Використання:
  snowfall                 запустити Снігопад (значок ❄ біля годинника) і відкрити налаштування
  snowfall on              увімкнути сніг (і запам&apos;ятати)
  snowfall off             вимкнути сніг
  snowfall toggle          перемкнути: увімкнути, якщо вимкнено, і навпаки
  snowfall restart         перезапустити сніг
  snowfall status [--json] показати, чи йде сніг (код виходу 0 — йде, 1 — ні)
  snowfall shake           струсити сніг з усіх вікон
  snowfall clear           прибрати весь сніг
  snowfall stats           діагностика у форматі JSON
  snowfall settings        відкрити вікно налаштувань
  snowfall quit            закрити Снігопад (значок ❄ зникне)
  snowfall help            ця довідка
  snowfall --version       версія

Приклади:
  snowfall toggle          # те саме, що клацання по ❄
  snowfall status; if ($LASTEXITCODE -eq 0) { &quot;сніг іде&quot; }

Коди виходу: 0 — успіх, 1 — сніг вимкнено (status), 2 — помилка, 64 — невідома команда.
Налаштування зберігаються в %2.
</translation>
    </message>
    <message>
        <source>Snowfall %1 — snow on the KDE Plasma desktop (a KWin effect)

Usage:
  snowfall                 open the settings window
  snowfall on              turn the snow on (and remember it after a restart)
  snowfall off             turn the snow off
  snowfall toggle          on if it is off, off if it is on
  snowfall restart         restart the effect (pick up a newly installed version without logging out)
  snowfall status [--json] show whether it is snowing (exit code 0 — snowing, 1 — not)
  snowfall shake           shake the snow off all windows
  snowfall clear           clear all snow
  snowfall stats           effect diagnostics as JSON
  snowfall install-user [--yes]   (AppImage) install the effect into your home folder without sudo
  snowfall uninstall-user  remove what install-user installed
  snowfall help            this help
  snowfall --version       version

Examples:
  snowfall toggle          # the same as the ❄ button on the panel
  snowfall status &amp;&amp; echo &quot;it is snowing&quot;

Exit codes: 0 — success, 1 — snow is off (status), 2 — error or KWin does not respond,
3 — the effect is not installed, 64 — unknown command.
Settings are stored in ~/.config/snowfallrc.
</source>
        <translation>Снігопад %1 — сніг на робочому столі KDE Plasma (ефект KWin)

Використання:
  snowfall                 відкрити вікно налаштувань
  snowfall on              увімкнути сніг (і запам&apos;ятати після перезапуску)
  snowfall off             вимкнути сніг
  snowfall toggle          перемкнути: увімкнути, якщо вимкнено, і навпаки
  snowfall restart         перезапустити ефект (підхопити щойно встановлену версію без виходу з сесії)
  snowfall status [--json] показати, чи йде сніг (код виходу 0 — йде, 1 — ні)
  snowfall shake           струсити сніг з усіх вікон
  snowfall clear           прибрати весь сніг
  snowfall stats           діагностика ефекту у форматі JSON
  snowfall install-user [--yes]   (AppImage) встановити ефект у домашню теку без sudo
  snowfall uninstall-user  прибрати те, що встановив install-user
  snowfall help            ця довідка
  snowfall --version       версія

Приклади:
  snowfall toggle          # те саме, що кнопка ❄ на панелі
  snowfall status &amp;&amp; echo &quot;сніг іде&quot;

Коди виходу: 0 — успіх, 1 — сніг вимкнено (status), 2 — помилка або KWin не відповідає,
3 — ефект не встановлено, 64 — невідома команда.
Налаштування зберігаються в ~/.config/snowfallrc.
</translation>
    </message>
    <message>
        <source>The Snowfall effect is not installed or KWin does not see it yet (after install-user, log out and back in).</source>
        <translation>Ефект Снігопад не встановлено або KWin ще його не бачить (після install-user потрібно перезайти в сесію).</translation>
    </message>
    <message>
        <source>snowing</source>
        <translation>йде</translation>
    </message>
    <message>
        <source>off</source>
        <translation>вимкнено</translation>
    </message>
    <message>
        <source>Snow is falling ❄</source>
        <translation>Сніг пішов ❄</translation>
    </message>
    <message>
        <source>Snow stopped</source>
        <translation>Сніг зупинено</translation>
    </message>
    <message>
        <source>Snow restarted</source>
        <translation>Сніг перезапущено</translation>
    </message>
    <message>
        <source>Snow restarted, version %1</source>
        <translation>Сніг перезапущено, версія %1</translation>
    </message>
    <message>
        <source>Effect restarted</source>
        <translation>Ефект перезапущено</translation>
    </message>
    <message>
        <source>Effect restarted, version %1</source>
        <translation>Ефект перезапущено, версія %1</translation>
    </message>
    <message>
        <source>Effect version %1 is running, %2 is installed. This old version cannot update on the fly — log out and back in (only once).</source>
        <translation>Працює версія ефекту %1, встановлено %2. Ця стара версія не вміє оновлюватися на ходу — вийдіть із сесії та увійдіть знову (лише один раз).</translation>
    </message>
    <message>
        <source>The snow is off now (snowfall on).</source>
        <translation>Сніг зараз вимкнено (snowfall on).</translation>
    </message>
    <message>
        <source>Snowfall closed</source>
        <translation>Снігопад закрито</translation>
    </message>
    <message>
        <source>install-user works only from the AppImage. The .deb package installs everything by itself.</source>
        <translation>install-user працює лише з AppImage. Пакет .deb встановлює все сам.</translation>
    </message>
    <message>
        <source>This will be created (only in your home folder):</source>
        <translation>Буде створено (лише у вашій домашній теці):</translation>
    </message>
    <message>
        <source>Continue? [y/N] </source>
        <translation>Продовжити? [т/N] </translation>
    </message>
    <message>
        <source>Cancelled.</source>
        <translation>Скасовано.</translation>
    </message>
    <message>
        <source>Done. Log out and back in — then KWin will see the effect.</source>
        <translation>Готово. Вийдіть із сесії та увійдіть знову — після цього KWin побачить ефект.</translation>
    </message>
    <message>
        <source>Removed. Your settings (~/.config/snowfallrc) are kept.</source>
        <translation>Прибрано. Ваші налаштування (~/.config/snowfallrc) збережено.</translation>
    </message>
    <message>
        <source>Unknown command: %1. Help: snowfall help</source>
        <translation>Невідома команда: %1. Довідка: snowfall help</translation>
    </message>
    <message>
        <source>Snowfall</source>
        <translation>Снігопад</translation>
    </message>
    <message>
        <source>both ways</source>
        <translation>в обидва боки</translation>
    </message>
    <message>
        <source>to the left</source>
        <translation>вліво</translation>
    </message>
    <message>
        <source>to the right</source>
        <translation>вправо</translation>
    </message>
    <message>
        <source>Snowfall %1 — settings</source>
        <translation>Снігопад %1 — налаштування</translation>
    </message>
    <message>
        <source>Help (F1)</source>
        <translation>Довідка (F1)</translation>
    </message>
    <message>
        <source>Install for me…</source>
        <translation>Встановити для мене…</translation>
    </message>
    <message>
        <source>Density</source>
        <translation>Густота</translation>
    </message>
    <message>
        <source>How many flakes are in the air</source>
        <translation>Скільки сніжинок у повітрі</translation>
    </message>
    <message>
        <source>%1 / Mpx</source>
        <translation>%1 / Мпікс</translation>
    </message>
    <message>
        <source>Flake size</source>
        <translation>Розмір сніжинок</translation>
    </message>
    <message>
        <source>Fall speed</source>
        <translation>Швидкість падіння</translation>
    </message>
    <message>
        <source>Wind</source>
        <translation>Вітер</translation>
    </message>
    <message>
        <source>Strength</source>
        <translation>Сила</translation>
    </message>
    <message>
        <source>0 — no wind</source>
        <translation>0 — безвітря</translation>
    </message>
    <message>
        <source>%1 px/s</source>
        <translation>%1 px/с</translation>
    </message>
    <message>
        <source>Gustiness</source>
        <translation>Поривчастість</translation>
    </message>
    <message>
        <source>How random the wind is: steady or with sharp gusts</source>
        <translation>Наскільки вітер рандомний: рівний чи з різкими поривами</translation>
    </message>
    <message>
        <source>Direction</source>
        <translation>Напрямок</translation>
    </message>
    <message>
        <source>Drifts</source>
        <translation>Замети</translation>
    </message>
    <message>
        <source>On all windows</source>
        <translation>На всіх вікнах</translation>
    </message>
    <message>
        <source>Only on inactive windows</source>
        <translation>Лише на неактивних</translation>
    </message>
    <message>
        <source>Only on the active window</source>
        <translation>Лише на активному</translation>
    </message>
    <message>
        <source>Nowhere</source>
        <translation>Не налипає</translation>
    </message>
    <message>
        <source>Snow sticks to</source>
        <translation>Налипання на вікна</translation>
    </message>
    <message>
        <source>Accumulation speed</source>
        <translation>Швидкість накопичення</translation>
    </message>
    <message>
        <source>Maximum drift height</source>
        <translation>Найбільша висота замету</translation>
    </message>
    <message>
        <source>Snow settles on the panel and the bottom of the screen</source>
        <translation>Сніг лягає на панель і низ екрана</translation>
    </message>
    <message>
        <source>Snow height at the bottom</source>
        <translation>Висота снігу внизу</translation>
    </message>
    <message>
        <source>Melting</source>
        <translation>Танення</translation>
    </message>
    <message>
        <source>How many pixels per minute the snow sinks</source>
        <translation>На скільки пікселів за хвилину осідає сніг</translation>
    </message>
    <message>
        <source>%1 px/min</source>
        <translation>%1 px/хв</translation>
    </message>
    <message>
        <source>Shake sensitivity</source>
        <translation>Чутливість до струшування</translation>
    </message>
    <message>
        <source>Higher: snow falls off even when a window is just dragged quickly</source>
        <translation>Більше — сніг злітає навіть від швидкого перетягування</translation>
    </message>
    <message>
        <source>Appearance</source>
        <translation>Вигляд</translation>
    </message>
    <message>
        <source>Above windows</source>
        <translation>Поверх вікон</translation>
    </message>
    <message>
        <source>Only on the desktop, behind windows</source>
        <translation>Лише на стільниці, за вікнами</translation>
    </message>
    <message>
        <source>Where snow falls</source>
        <translation>Де падає сніг</translation>
    </message>
    <message>
        <source>Hide snow over fullscreen windows and games</source>
        <translation>Ховати сніг над повноекранними вікнами та іграми</translation>
    </message>
    <message>
        <source>As in the system</source>
        <translation>Як у системі</translation>
    </message>
    <message>
        <source>Light</source>
        <translation>Світла</translation>
    </message>
    <message>
        <source>Dark</source>
        <translation>Темна</translation>
    </message>
    <message>
        <source>Theme of this window</source>
        <translation>Тема цього вікна</translation>
    </message>
    <message>
        <source>Language</source>
        <translation>Мова</translation>
    </message>
    <message>
        <source>Shake all</source>
        <translation>Струсити все</translation>
    </message>
    <message>
        <source>Shake the snow off all windows</source>
        <translation>Скинути сніг з усіх вікон</translation>
    </message>
    <message>
        <source>Clear all snow</source>
        <translation>Прибрати весь сніг</translation>
    </message>
    <message>
        <source>Restart</source>
        <translation>Перезапустити</translation>
    </message>
    <message>
        <source>Restart the snow</source>
        <translation>Перезапустити сніг</translation>
    </message>
    <message>
        <source>Restart the effect: pick up a newly installed version without logging out</source>
        <translation>Перезапустити ефект: підхопити щойно встановлену нову версію без виходу з сесії</translation>
    </message>
    <message>
        <source>Defaults</source>
        <translation>Типові значення</translation>
    </message>
    <message>
        <source>Close</source>
        <translation>Закрити</translation>
    </message>
    <message>
        <source>Snow is falling</source>
        <translation>Сніг іде</translation>
    </message>
    <message>
        <source>Snow is off</source>
        <translation>Сніг вимкнено</translation>
    </message>
    <message>
        <source>Changes apply immediately.</source>
        <translation>Зміни застосовуються одразу.</translation>
    </message>
    <message>
        <source>Click to turn the snow on.</source>
        <translation>Натисніть, щоб увімкнути сніг.</translation>
    </message>
    <message>
        <source>Version %1</source>
        <translation>Версія %1</translation>
    </message>
    <message>
        <source> · effect %1 is running now — click “Restart”</source>
        <translation> · зараз працює ефект %1 — натисніть «Перезапустити»</translation>
    </message>
    <message>
        <source>Portable mode: for KWin to draw the snow, the effect has to be copied into your home folder once (no administrator password needed).</source>
        <translation>Портативний режим: щоб KWin міг малювати сніг, ефект треба один раз скопіювати у вашу домашню теку (без пароля адміністратора).</translation>
    </message>
    <message>
        <source>The effect is installed in your home folder. Log out and back in — then KWin will see it.</source>
        <translation>Ефект встановлено в домашню теку. Вийдіть із сесії та увійдіть знову — після цього KWin його побачить.</translation>
    </message>
    <message>
        <source>The effect is not installed. Install the snowfall package (.deb) or run the AppImage.</source>
        <translation>Ефект не встановлено. Встановіть пакет snowfall (.deb) або запустіть AppImage.</translation>
    </message>
    <message>
        <source>This will be created (only in your home folder):

• %1

All of it can be removed with “snowfall uninstall-user”.
After installing, log out and back in.</source>
        <translation>Буде створено (лише у вашій домашній теці):

• %1

Видалити все це можна командою «snowfall uninstall-user».
Після встановлення вийдіть із сесії та увійдіть знову.</translation>
    </message>
    <message>
        <source>Install Snowfall for me</source>
        <translation>Встановити Снігопад для мене</translation>
    </message>
    <message>
        <source>Done. Log out and back in — the snow will start by itself.</source>
        <translation>Готово. Вийдіть із сесії та увійдіть знову — сніг почне падати сам.</translation>
    </message>
    <message>
        <source>Could not copy %1 → %2</source>
        <translation>Не вдалося скопіювати %1 → %2</translation>
    </message>
    <message>
        <source>KWin effect: %1</source>
        <translation>Ефект KWin: %1</translation>
    </message>
    <message>
        <source>Panel button: %1</source>
        <translation>Кнопка для панелі: %1</translation>
    </message>
    <message>
        <source>Application menu entry: %1</source>
        <translation>Пункт у меню застосунків: %1</translation>
    </message>
    <message>
        <source>snowfall command: %1 → this AppImage</source>
        <translation>Команда snowfall: %1 → цей AppImage</translation>
    </message>
    <message>
        <source>Effect path for KWin (works from the next login): %1</source>
        <translation>Шлях до ефекту для KWin (діє з наступного входу): %1</translation>
    </message>
    <message>
        <source>List of installed files (for removal): %1</source>
        <translation>Список встановленого (для видалення): %1</translation>
    </message>
    <message>
        <source>Could not write %1</source>
        <translation>Не вдалося записати %1</translation>
    </message>
    <message>
        <source>Installing into the home folder is only available from the AppImage.</source>
        <translation>Встановлення в домашню теку доступне лише з AppImage.</translation>
    </message>
    <message>
        <source>Snowfall is already installed as a .deb package. A copy in the home folder would hide it and its updates — update with the package (sudo apt install ./snowfall_….deb).</source>
        <translation>Снігопад уже встановлено пакетом .deb. Копія в домашній теці затулила б його та його оновлення — оновлюйте пакетом (sudo apt install ./snowfall_….deb).</translation>
    </message>
    <message>
        <source>Snowfall is not installed in the home folder.</source>
        <translation>Снігопад не встановлено в домашню теку.</translation>
    </message>
    <message>
        <source>Shader %1 did not compile: %2</source>
        <translation>Шейдер %1 не скомпілювався: %2</translation>
    </message>
    <message>
        <source>Direct3D 11 is not available: %1</source>
        <translation>Direct3D 11 недоступний: %1</translation>
    </message>
    <message>
        <source>DXGI 1.2 is not available (Windows 10 or newer is required)</source>
        <translation>DXGI 1.2 недоступний (потрібна Windows 10 або новіша)</translation>
    </message>
    <message>
        <source>DirectComposition is not available: %1</source>
        <translation>DirectComposition недоступний: %1</translation>
    </message>
    <message>
        <source>Could not create Direct3D buffers</source>
        <translation>Не вдалося створити буфери Direct3D</translation>
    </message>
    <message>
        <source>Could not create Direct3D shaders</source>
        <translation>Не вдалося створити шейдери Direct3D</translation>
    </message>
    <message>
        <source>Could not create the snow window (%1)</source>
        <translation>Не вдалося створити вікно снігу (%1)</translation>
    </message>
    <message>
        <source>Could not prepare the snow display (DirectComposition, 0x%1)</source>
        <translation>Не вдалося підготувати показ снігу (DirectComposition, 0x%1)</translation>
    </message>
    <message>
        <source>The snow could not be started.</source>
        <translation>Сніг не вдалося запустити.</translation>
    </message>
    <message>
        <source>Snow is falling. The ❄ icon next to the clock: a click turns the snow on and off, a right click opens the menu and settings.</source>
        <translation>Сніг іде. Значок ❄ біля годинника: клацання вмикає й вимикає сніг, права кнопка — меню й налаштування.</translation>
    </message>
    <message>
        <source>Shake the snow off</source>
        <translation>Струсити сніг</translation>
    </message>
    <message>
        <source>Settings…</source>
        <translation>Налаштування…</translation>
    </message>
    <message>
        <source>Start with Windows</source>
        <translation>Запускати разом із Windows</translation>
    </message>
    <message>
        <source>Quit</source>
        <translation>Вийти</translation>
    </message>
    <message>
        <source>Snowfall %1 — snow is falling</source>
        <translation>Снігопад %1 — сніг іде</translation>
    </message>
    <message>
        <source>Snowfall %1 — snow is off</source>
        <translation>Снігопад %1 — сніг вимкнено</translation>
    </message>
    <message>
        <source>Could not start %1</source>
        <translation>Не вдалося запустити %1</translation>
    </message>
    <message>
        <source>Snowfall started but does not respond.</source>
        <translation>Снігопад запустився, але не відповідає.</translation>
    </message>
    <message>
        <source>The effect was not found in KWin.</source>
        <translation>Ефект не знайдено в KWin.</translation>
    </message>
    <message>
        <source>Updates</source>
        <translation>Оновлення</translation>
    </message>
    <message>
        <source>Check for new versions once a day (asks GitHub)</source>
        <translation>Перевіряти нові версії раз на день (запит до GitHub)</translation>
    </message>
    <message>
        <source>Check for updates</source>
        <translation>Перевірити оновлення</translation>
    </message>
    <message>
        <source>Checking…</source>
        <translation>Перевіряю…</translation>
    </message>
    <message>
        <source>You have the latest version.</source>
        <translation>У вас найновіша версія.</translation>
    </message>
    <message>
        <source>Version %1 is available.</source>
        <translation>Доступна версія %1.</translation>
    </message>
    <message>
        <source>Update to %1</source>
        <translation>Оновити до %1</translation>
    </message>
    <message>
        <source>Download %1…</source>
        <translation>Завантажити %1…</translation>
    </message>
    <message>
        <source>Downloading… %1 %</source>
        <translation>Завантаження… %1 %</translation>
    </message>
    <message>
        <source>Downloading…</source>
        <translation>Завантаження…</translation>
    </message>
    <message>
        <source>Installing version %1…</source>
        <translation>Встановлення версії %1…</translation>
    </message>
    <message>
        <source>Updated to %1. Reopen this window to see the new version.</source>
        <translation>Оновлено до %1. Відкрийте це вікно знову, щоб побачити нову версію.</translation>
    </message>
    <message>
        <source>Could not check for updates: %1</source>
        <translation>Не вдалося перевірити оновлення: %1</translation>
    </message>
    <message>
        <source>GitHub limits how often it can be asked from one network. Try again later (after %1).</source>
        <translation>GitHub обмежує, як часто його можна питати з однієї мережі. Спробуйте пізніше (після %1).</translation>
    </message>
    <message>
        <source>GitHub limits how often it can be asked from one network. Try again later.</source>
        <translation>GitHub обмежує, як часто його можна питати з однієї мережі. Спробуйте пізніше.</translation>
    </message>
    <message>
        <source>GitHub answered with error %1. Try again later.</source>
        <translation>GitHub відповів помилкою %1. Спробуйте пізніше.</translation>
    </message>
    <message>
        <source>GitHub did not answer in time. Check the internet connection and try again later.</source>
        <translation>GitHub не відповів вчасно. Перевірте з&apos;єднання з інтернетом і спробуйте пізніше.</translation>
    </message>
    <message>
        <source>Could not check for updates: unexpected answer from GitHub.</source>
        <translation>Не вдалося перевірити оновлення: неочікувана відповідь GitHub.</translation>
    </message>
    <message>
        <source>Could not download the update.</source>
        <translation>Не вдалося завантажити оновлення.</translation>
    </message>
    <message>
        <source>The downloaded update is damaged (checksum mismatch). Nothing was installed.</source>
        <translation>Завантажене оновлення пошкоджене (контрольна сума не збігається). Нічого не встановлено.</translation>
    </message>
    <message>
        <source>Could not start the installer.</source>
        <translation>Не вдалося запустити інсталятор.</translation>
    </message>
    <message>
        <source>The update was cancelled.</source>
        <translation>Оновлення скасовано.</translation>
    </message>
    <message>
        <source>Snowfall %1 is available</source>
        <translation>Доступний Снігопад %1</translation>
    </message>
    <message>
        <source>Click here, then “Update to %1” in the settings.</source>
        <translation>Клацніть тут, а потім «Оновити до %1» у налаштуваннях.</translation>
    </message>
    <message>
        <source>
Other desktops (GNOME, Sway, Hyprland, Xfce, …) and Plasma without the effect: a background process draws
the snow over the windows. `snowfall on` starts it by itself.
  snowfall daemon [--background]   run that process (the ❄ tray icon, if the desktop has a tray)
  snowfall settings        open the settings window
  snowfall quit            stop the background process
  SNOWFALL_ENGINE=overlay|kwin-effect   choose the engine yourself
</source>
        <translation>
Інші стільниці (GNOME, Sway, Hyprland, Xfce, …) і Plasma без ефекту: сніг поверх вікон малює фоновий
процес. `snowfall on` запускає його сам.
  snowfall daemon [--background]   запустити цей процес (значок ❄ у треї, якщо він є на стільниці)
  snowfall settings        відкрити вікно налаштувань
  snowfall quit            зупинити фоновий процес
  SNOWFALL_ENGINE=overlay|kwin-effect   обрати рушій самостійно
</translation>
    </message>
    <message>
        <source>The KWin effect draws the snow on this desktop; the background process is not needed.</source>
        <translation>На цьому робочому столі сніг малює ефект KWin; фоновий процес не потрібен.</translation>
    </message>
    <message>
        <source>Install the extension</source>
        <translation>Встановити розширення</translation>
    </message>
    <message>
        <source>Start Snowfall at login</source>
        <translation>Запускати Снігопад під час входу</translation>
    </message>
    <message>
        <source>Install updates automatically when no password is needed</source>
        <translation>Встановлювати оновлення автоматично, коли не потрібен пароль</translation>
    </message>
    <message>
        <source>The portable version cannot replace its own folder while it runs: new versions are only announced.</source>
        <translation>Портативна версія не може замінити власну теку, поки працює: про нові версії лише повідомляється.</translation>
    </message>
    <message>
        <source>Installing a system package always asks for your password, so new versions are only announced.</source>
        <translation>Встановлення системного пакета завжди потребує пароля, тож про нові версії лише повідомляється.</translation>
    </message>
    <message>
        <source>Snowfall updated to %1</source>
        <translation>Снігопад оновлено до %1</translation>
    </message>
    <message>
        <source>Drawn by the KWin effect</source>
        <translation>Малює ефект KWin</translation>
    </message>
    <message>
        <source>Drawn by Snowfall over the windows (%1, windows: %2)</source>
        <translation>Малює Снігопад поверх вікон (%1, вікна: %2)</translation>
    </message>
    <message>
        <source>Drawn by Snowfall over the windows</source>
        <translation>Малює Снігопад поверх вікон</translation>
    </message>
    <message>
        <source>The GNOME Shell extension is installed. Log out and back in once — then snow piles up on windows too.</source>
        <translation>Розширення GNOME Shell встановлено. Вийдіть і увійдіть знову (один раз) — тоді сніг ляже й на вікна.</translation>
    </message>
    <message>
        <source>Snow lies only on the ground: GNOME does not tell other programs where windows are. A small GNOME Shell extension from Snowfall does.</source>
        <translation>Сніг лежить лише на землі: GNOME не повідомляє іншим програмам, де вікна. Це робить невелике розширення GNOME Shell від Снігопаду.</translation>
    </message>
    <message>
        <source>Done. Log out and back in once — then snow piles up on windows too.</source>
        <translation>Готово. Вийдіть і увійдіть знову (один раз) — тоді сніг ляже й на вікна.</translation>
    </message>
    <message>
        <source>Snow is falling. The ❄ icon in the panel: a click turns the snow on and off, a right click opens the menu and settings.</source>
        <translation>Сніг іде. Значок ❄ на панелі: клік вмикає й вимикає сніг, правий клік відкриває меню й налаштування.</translation>
    </message>
    <message>
        <source>Start at login</source>
        <translation>Запускати під час входу</translation>
    </message>
    <message>
        <source>The portable version cannot replace its own folder while it runs, so the download page opens instead.</source>
        <translation>Портативна версія не може замінити власну теку, поки працює, тому відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>The AppImage file or its folder is not writable, so the download page opens instead.</source>
        <translation>Файл AppImage або його тека недоступні для запису, тому відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>The release has no package for this system, so the download page opens instead.</source>
        <translation>У випуску немає пакета для цієї системи, тому відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>This release is not signed, so it cannot be installed from here: the download page opens instead.</source>
        <translation>Цей випуск не підписано, тому встановити його звідси не можна: відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>The release signature is not valid, so it cannot be installed from here: the download page opens instead.</source>
        <translation>Підпис випуску недійсний, тому встановити його звідси не можна: відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>Could not download the release signature, so the download page opens instead.</source>
        <translation>Не вдалося завантажити підпис випуску, тому відкриється сторінка завантаження.</translation>
    </message>
    <message>
        <source>The update is not signed by Snowfall (signature check failed). Nothing was installed.</source>
        <translation>Оновлення не підписане Снігопадом (перевірка підпису не пройшла). Нічого не встановлено.</translation>
    </message>
    <message>
        <source>This copy of Snowfall cannot install updates by itself.</source>
        <translation>Ця копія Снігопаду не може встановлювати оновлення сама.</translation>
    </message>
    <message>
        <source>The package could not be installed (%1 exit code %2).</source>
        <translation>Не вдалося встановити пакет (%1, код виходу %2).</translation>
    </message>
    <message>
        <source>Could not replace the AppImage: %1</source>
        <translation>Не вдалося замінити AppImage: %1</translation>
    </message>
    <message>
        <source>Snowfall %1 is downloaded, but refreshing the installation in the home folder failed. Run: %2 install-user</source>
        <translation>Снігопад %1 завантажено, але оновити встановлення в домашній теці не вдалося. Виконайте: %2 install-user</translation>
    </message>
    <message>
        <source>OpenGL is not available</source>
        <translation>OpenGL недоступний</translation>
    </message>
    <message>
        <source>The snow window type “%1” needs a Wayland session.</source>
        <translation>Тип вікна снігу «%1» потребує сеансу Wayland.</translation>
    </message>
    <message>
        <source>This build of Snowfall cannot draw on Wayland without KWin (LayerShellQt is missing).</source>
        <translation>Ця збірка Снігопаду не вміє малювати у Wayland без KWin (немає LayerShellQt).</translation>
    </message>
    <message>
        <source>No graphical session: neither WAYLAND_DISPLAY nor DISPLAY is set.</source>
        <translation>Немає графічного сеансу: не задано ні WAYLAND_DISPLAY, ні DISPLAY.</translation>
    </message>
    <message>
        <source>Cannot connect to the display (%1): the compositor is not running or still starting.</source>
        <translation>Не вдається під’єднатися до дисплея (%1): композитор не запущений або ще стартує.</translation>
    </message>
    <message>
        <source>The snow window type “%1” needs X11 or XWayland.</source>
        <translation>Тип вікна снігу «%1» потребує X11 або XWayland.</translation>
    </message>
    <message>
        <source>Unknown SNOWFALL_SURFACE value: %1 (use layershell or x11).</source>
        <translation>Невідоме значення SNOWFALL_SURFACE: %1 (layershell або x11).</translation>
    </message>
    <message>
        <source>Snow cannot be drawn on this display (%1).</source>
        <translation>На цьому дисплеї сніг намалювати неможливо (%1).</translation>
    </message>
    <message>
        <source>The desktop has no compositor, so a transparent snow window is impossible. Turn on compositing in the window manager&apos;s settings (or start one, e.g. picom).</source>
        <translation>На робочому столі немає композитора, тому прозоре вікно зі снігом неможливе. Увімкніть композитинг у налаштуваннях віконного менеджера (або запустіть його, напр. picom).</translation>
    </message>
    <message>
        <source>Effects</source>
        <translation>Ефекти</translation>
    </message>
    <message>
        <source>Snow</source>
        <translation>Сніг</translation>
    </message>
    <message>
        <source>Fireflies</source>
        <translation>Світлячки</translation>
    </message>
    <message>
        <source>Garland</source>
        <translation>Гірлянда</translation>
    </message>
    <message>
        <source>Custom</source>
        <translation>Свій</translation>
    </message>
    <message>
        <source>Ready-made looks; changing anything below makes it your own</source>
        <translation>Готові варіанти вигляду; будь-яка зміна нижче робить його вашим власним</translation>
    </message>
    <message>
        <source>Style</source>
        <translation>Стиль</translation>
    </message>
    <message>
        <source>White</source>
        <translation>Білий</translation>
    </message>
    <message>
        <source>Ice blue</source>
        <translation>Крижаний</translation>
    </message>
    <message>
        <source>Gold</source>
        <translation>Золотий</translation>
    </message>
    <message>
        <source>Firefly</source>
        <translation>Світлячковий</translation>
    </message>
    <message>
        <source>Pink</source>
        <translation>Рожевий</translation>
    </message>
    <message>
        <source>Lilac</source>
        <translation>Бузковий</translation>
    </message>
    <message>
        <source>Red</source>
        <translation>Червоний</translation>
    </message>
    <message>
        <source>Green</source>
        <translation>Зелений</translation>
    </message>
    <message>
        <source>Several colours, like a garland</source>
        <translation>Різнокольоровий, як гірлянда</translation>
    </message>
    <message>
        <source>A colour of your own</source>
        <translation>Свій колір</translation>
    </message>
    <message>
        <source>Snow colour</source>
        <translation>Колір снігу</translation>
    </message>
    <message>
        <source>Colour</source>
        <translation>Колір</translation>
    </message>
    <message>
        <source>Brightness</source>
        <translation>Яскравість</translation>
    </message>
    <message>
        <source>Above 100 % the flakes shine around themselves</source>
        <translation>Понад 100 % сніжинки сяють навколо себе</translation>
    </message>
    <message>
        <source>Glow</source>
        <translation>Світіння</translation>
    </message>
    <message>
        <source>A soft light around every flake that lights up what lies below it</source>
        <translation>М&apos;яке світло навколо кожної сніжинки, що підсвічує те, що під нею</translation>
    </message>
    <message>
        <source>Twinkle strength</source>
        <translation>Сила мерехтіння</translation>
    </message>
    <message>
        <source>0 — steady light; 100 % — flakes fade out completely</source>
        <translation>0 — рівне світло; 100 % — сніжинки згасають повністю</translation>
    </message>
    <message>
        <source>All the way to the right: steady light</source>
        <translation>Повністю праворуч: постійне світло</translation>
    </message>
    <message>
        <source>steady</source>
        <translation>постійно</translation>
    </message>
    <message>
        <source>every %1 s</source>
        <translation>кожні %1 с</translation>
    </message>
    <message>
        <source>Twinkle speed</source>
        <translation>Швидкість мерехтіння</translation>
    </message>
    <message>
        <source>Each flake on its own</source>
        <translation>Кожна сама по собі</translation>
    </message>
    <message>
        <source>In a wave across the screen</source>
        <translation>Хвилею по екрану</translation>
    </message>
    <message>
        <source>All together</source>
        <translation>Усі разом</translation>
    </message>
    <message>
        <source>How they twinkle</source>
        <translation>Як мерехтять</translation>
    </message>
    <message>
        <source>Falls like snow</source>
        <translation>Падає, як сніг</translation>
    </message>
    <message>
        <source>Flies around like fireflies</source>
        <translation>Літає, як світлячки</translation>
    </message>
    <message>
        <source>Fireflies fly around in the air and never settle on windows</source>
        <translation>Світлячки літають у повітрі й не сідають на вікна</translation>
    </message>
    <message>
        <source>Motion</source>
        <translation>Рух</translation>
    </message>
</context>
</TS>
