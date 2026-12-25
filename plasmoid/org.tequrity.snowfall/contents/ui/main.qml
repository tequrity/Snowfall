import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasma5support as P5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    property bool snowing: false
    property bool available: true
    // Works both with the .deb (/usr/bin) and the AppImage user install (~/.local/bin).
    readonly property string cli: "S=$(command -v snowfall || echo \"$HOME/.local/bin/snowfall\"); \"$S\" "
    // The language chosen in Snowfall's settings (reported by `snowfall status --json`); English until known.
    property bool uk: false
    function tr(en, ukText) { return uk ? ukText : en }

    preferredRepresentation: compactRepresentation
    toolTipMainText: tr("Snowfall", "Снігопад")
    toolTipSubText: !available ? tr("The effect is not installed. Click to open the settings", "Ефект не встановлено. Клацніть, щоб відкрити налаштування")
                  : snowing ? tr("Snow is falling. Click to stop it", "Сніг іде. Клацніть, щоб зупинити")
                  : tr("Snow is off. Click to start it", "Сніг вимкнено. Клацніть, щоб запустити")

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: root.tr("Snow settings…", "Налаштування снігу…")
            icon.name: "configure"
            onTriggered: root.run("")
        },
        PlasmaCore.Action {
            text: root.tr("Shake the snow off windows", "Струсити сніг з вікон")
            icon.name: "transform-move"
            enabled: root.snowing
            onTriggered: root.run("shake")
        },
        PlasmaCore.Action {
            text: root.tr("Restart (pick up a new version)", "Перезапустити (підхопити нову версію)")
            icon.name: "view-refresh"
            enabled: root.snowing
            onTriggered: root.run("restart")
        },
        PlasmaCore.Action {
            text: root.tr("Clear all snow", "Прибрати весь сніг")
            icon.name: "edit-clear-all"
            enabled: root.snowing
            onTriggered: root.run("clear")
        }
    ]

    P5Support.DataSource {
        id: exec
        engine: "executable"
        connectedSources: []
        onNewData: (source, data) => {
            if (source.endsWith(" status --json")) {
                const code = data["exit code"];
                root.snowing = code === 0;
                root.available = code === 0 || code === 1;
                try {
                    const lang = JSON.parse(data["stdout"]).language;
                    if (lang) {
                        root.uk = lang === "uk";
                    }
                } catch (e) {
                    // no JSON (effect not installed): keep the language as it is
                }
            } else {
                recheck.restart();
            }
            disconnectSource(source);
        }
    }

    function run(action) {
        // A trailing "&" for the GUI so the data engine does not wait for the window to close.
        exec.connectSource(cli + action + (action === "" ? " >/dev/null 2>&1 &" : ""));
    }

    Timer { id: recheck; interval: 400; onTriggered: root.run("status --json") }
    Timer { interval: 3000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.run("status --json") }

    compactRepresentation: MouseArea {
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        onClicked: mouse => {
            if (mouse.button === Qt.MiddleButton || !root.available) {
                root.run("");
                return;
            }
            root.snowing = !root.snowing;
            root.run("toggle");
        }
        Kirigami.Icon {
            anchors.fill: parent
            source: "weather-snow"
            active: parent.containsMouse
            opacity: root.snowing ? 1.0 : 0.45
        }
    }
    fullRepresentation: compactRepresentation
}
