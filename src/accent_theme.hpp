// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QtWidgets>
#include <QRegularExpression>
#include <QPainter>
#include <QPixmap>
#include <cmath>

namespace darkelf {
struct AccentPreset { const char *id; const char *name; const char *color; };
inline constexpr AccentPreset accents[] = {
    {"purple","Purple","#A855F7"},
    {"blue","Blue","#3B82F6"},
    {"green","Emerald","#10B981"},
    {"red","Red","#EF4444"},
    {"orange","Orange","#F97316"},
    {"cyan","Cyan","#06B6D4"},
    {"rose","Pink","#EC4899"},
    {"amber","Yellow","#EAB308"},
    {"violet","Violet","#8B5CF6"},
    {"teal","Teal","#14B8A6"}
};
inline const AccentPreset &accentPreset(const QString &id) {
    for (const auto &preset : accents)
        if (id == QLatin1String(preset.id)) return preset;
    for(const auto &preset:accents)
        if(QLatin1String(preset.id)==QLatin1String("violet")) return preset;
    return accents[0];
}
inline QColor accentTint(const QColor &original, const QString &id) {
    const auto &preset = accentPreset(id);
    if (QByteArray(preset.id) == "purple" || original.hslHueF() < 0 ||
        original.hslSaturationF() < 0.10f) return original;
    const QColor target(QString::fromLatin1(preset.color));
    const QColor reference(QStringLiteral("#c39aea"));
    const double hue = std::fmod(original.hslHueF() + target.hslHueF() -
                                 reference.hslHueF() + 1.0, 1.0);
    return QColor::fromHslF(float(hue), original.hslSaturationF(),
                           original.lightnessF(), original.alphaF());
}
inline double accentLuminance(const QColor &c) {
    const auto channel=[](double v){return v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);};
    return 0.2126*channel(c.redF())+0.7152*channel(c.greenF())+0.0722*channel(c.blueF());
}
inline QColor accentButtonFill(QColor c) {
    // Keep white button text at a minimum 4.5:1 contrast for every preset.
    for(int step=0;step<30 && 1.05/(accentLuminance(c)+0.05)<4.5;++step)
        c=c.darker(105);
    return c;
}
inline QColor accentInk(const QString &id) {
    return accentTint(QColor(QStringLiteral("#c39aea")), id);
}
inline QString accentHex(const QString &id) {
    return QString::fromLatin1(accentPreset(id).color);
}
inline QColor chromeColor(const QString &id) {
    const QColor accent(accentHex(id));
    const QColor base("#09090c");
    const double weight=0.24;
    return QColor::fromRgbF(float(base.redF()*(1-weight)+accent.redF()*weight),
                            float(base.greenF()*(1-weight)+accent.greenF()*weight),
                            float(base.blueF()*(1-weight)+accent.blueF()*weight));
}
inline QString &accentBaseStyle() {
    static QString style;
    return style;
}
inline QString accentStyle(const QString &id) {
    QString style = accentBaseStyle();
    // Reserve border space in every state; selected hover retains selection.
    style += QStringLiteral(R"(
        QListWidget#navigation::item {
            border:1px solid transparent;
            border-left:3px solid transparent;
            border-radius:7px;
        }
        QListWidget#navigation::item:hover {
            background:#24192e;border-color:#493657;
            border-left:3px solid #9e63cc;color:#eeeaf3;
        }
        QListWidget#navigation::item:selected,
        QListWidget#navigation::item:selected:hover {
            background:#382447;border-color:#80629a;
            border-left:3px solid #c39aea;color:#f4e5ff;
        }
        QMenu { border:1px solid #493657;padding:5px; }
        QMenu::item { padding:7px 24px 7px 12px;border-radius:5px; }
        QMenu::item:selected { background:#382447;color:#f4e5ff; }
        QMenu::item:disabled { color:#82748c; }
        QMenu::separator { height:1px;background:#493657;margin:4px 8px; }
        QAbstractItemView::item:hover { background:#24192e; }
        QAbstractItemView::item:selected:hover { background:#4b2f61; }
        QPushButton#primary { background:#70439a; }
        QPushButton#primary:hover { background:#784ba1; }
        QPushButton#primary:disabled {
            background:#18131d;color:#82748c;border-color:#292330;
        }
        QPushButton:focus { border-color:#b27cde; }
        QPushButton:hover:!enabled { background:#18131d; }
        QComboBox:hover,QLineEdit:hover,QSpinBox:hover { border-color:#9e63cc; }
        QComboBox#darkelfRoundedCombo {
            background:transparent;border:1px solid transparent;border-radius:8px;
            padding:8px 12px;min-height:20px;
        }
        QComboBox#darkelfRoundedCombo:hover,QComboBox#darkelfRoundedCombo:focus {
            border:1px solid transparent;
        }
        QWidget#darkelfRoundedPopup { background:transparent;border:0; }
        QListView#darkelfComboList { background:#1a1520;border:0;outline:0;padding:0; }
        QWidget#darkelfComboViewport { background:#1a1520;border:0; }
        QListView#darkelfComboList::item,
        QListView#darkelfComboList::item:hover,
        QListView#darkelfComboList::item:selected,
        QListView#darkelfComboList::item:selected:hover { background:transparent;border:0;padding:0; }

        QScrollBar::handle:vertical:hover,QScrollBar::handle:horizontal:hover { background:#9e63cc; }
        QProgressBar { border:1px solid #493657;border-radius:5px;text-align:center; }
        QProgressBar::chunk { background:#70439a;border-radius:4px; }
        QFrame#settingsCard,QFrame#aboutCard {background:#15111a;border:1px solid #493657;border-radius:10px;}
        QLabel#panelSectionTitle {color:#e6c5ff;font-size:16px;font-weight:700;}
        QLabel#panelNote {color:#b7adbf;font-size:12px;}
        QLabel#runtimeValue {color:#e6c5ff;}
        QLabel#aboutProduct {font-size:27px;font-weight:700;color:#f7f0ff;}
        QLabel#aboutVersion {background:#382447;color:#f4e5ff;border:1px solid #80629a;border-radius:9px;padding:4px 9px;font-weight:600;}
        QWidget#accentPicker,QAbstractButton#DarkelfAccentCircle {background:transparent;border:0;padding:0;}
        QScrollArea {background:transparent;border:0;}

    )");
    const QString chrome=QStringLiteral("QMainWindow,QWidget#topbar {background:%1;}").arg(chromeColor(id).name());
    if (QString::fromLatin1(accentPreset(id).id) == QStringLiteral("purple")) return style+chrome;
    const QRegularExpression hex(QStringLiteral("#[0-9a-fA-F]{6}\\b"));
    auto matches = hex.globalMatch(style);
    QList<QRegularExpressionMatch> found;
    while (matches.hasNext()) found.append(matches.next());
    for (auto it = found.crbegin(); it != found.crend(); ++it) {
        const auto original=it->captured();
        QColor tint=accentTint(QColor(original),id);
        if(original==QStringLiteral("#70439a") || original==QStringLiteral("#784ba1"))
            tint=accentButtonFill(tint);
        style.replace(it->capturedStart(), it->capturedLength(),tint.name());
    }
    return style+chrome;
}
inline void applyAccent(QApplication &app, const QString &id) {
    app.setProperty("darkelfAccentId",id);
    QPalette palette = app.palette();
    const auto shade = [&id](const char *hex) {
        return accentTint(QColor(QString::fromLatin1(hex)),id);
    };
    palette.setColor(QPalette::Highlight,shade("#4b2f61"));
    palette.setColor(QPalette::HighlightedText,QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::Link,accentInk(id));
    palette.setColor(QPalette::LinkVisited,shade("#a987cb"));
    palette.setColor(QPalette::Window,chromeColor(id));
    palette.setColor(QPalette::Base,shade("#111015"));
    palette.setColor(QPalette::AlternateBase,shade("#16131b"));
    palette.setColor(QPalette::WindowText,QColor(QStringLiteral("#eeeaf3")));
    palette.setColor(QPalette::Text,QColor(QStringLiteral("#eeeaf3")));
    palette.setColor(QPalette::ButtonText,QColor(QStringLiteral("#eeeaf3")));
    palette.setColor(QPalette::Disabled,QPalette::Text,shade("#82748c"));
    palette.setColor(QPalette::Disabled,QPalette::WindowText,shade("#82748c"));
    palette.setColor(QPalette::Disabled,QPalette::ButtonText,shade("#82748c"));
    app.setPalette(palette);
    app.setStyleSheet(accentStyle(id));
}
}
