#include "ui/i18n.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QGroupBox>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QTabWidget>
#include <QVariant>
#include <QWidget>

#include <utility>

namespace
{
    constexpr int kSourceRole = Qt::UserRole + 100;

    QString gLanguage = QStringLiteral("zh");
    QHash<QString, QString> gEnglish;
    QHash<QString, QString> gChinese;
    bool gEnglishLoaded = false;
    beamedge::client::I18n::LanguageChangedCallback gChangedCallback;

    void loadEnglish()
    {
        if (gEnglishLoaded)
            return;
        gEnglishLoaded = true;
        QFile file(QStringLiteral(":/i18n/en.json"));
        if (!file.open(QIODevice::ReadOnly))
            return;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject())
            return;
        const QJsonObject object = document.object();
        for (auto it = object.begin(); it != object.end(); ++it)
        {
            gEnglish.insert(it.key(), it.value().toString());
            gChinese.insert(it.value().toString(), it.key());
        }
    }

    QString toEnglish(const QString &text)
    {
        return gEnglish.value(text, text);
    }

    QString toChinese(const QString &text)
    {
        return gChinese.value(text, text);
    }

    template <typename Setter>
    void retranslateText(QObject *object, const char *sourceProperty,
                         const QString &current, Setter setter)
    {
        if (object == nullptr || current.isEmpty())
            return;
        if (gLanguage == QStringLiteral("en"))
        {
            if (!object->property(sourceProperty).isValid())
                object->setProperty(sourceProperty, current);
            setter(toEnglish(current));
        }
        else
        {
            const QVariant source = object->property(sourceProperty);
            if (source.isValid())
            {
                setter(source.toString());
            }
            else
            {
                const QString chinese = toChinese(current);
                object->setProperty(sourceProperty, chinese);
                setter(chinese);
            }
        }
    }

    void retranslateAction(QAction *action)
    {
        retranslateText(action, "i18n.zh.text", action->text(),
                        [action](const QString &text)
                        { action->setText(text); });
        retranslateText(action, "i18n.zh.tooltip", action->toolTip(),
                        [action](const QString &text)
                        { action->setToolTip(text); });
    }

    void retranslateWidget(QWidget *widget)
    {
        if (widget == nullptr)
            return;

        if (auto *label = qobject_cast<QLabel *>(widget))
            retranslateText(widget, "i18n.zh.text", label->text(),
                            [label](const QString &text)
                            { label->setText(text); });
        if (auto *button = qobject_cast<QAbstractButton *>(widget))
            retranslateText(widget, "i18n.zh.text", button->text(),
                            [button](const QString &text)
                            { button->setText(text); });
        if (auto *group = qobject_cast<QGroupBox *>(widget))
            retranslateText(widget, "i18n.zh.title", group->title(),
                            [group](const QString &text)
                            { group->setTitle(text); });
        if (auto *menu = qobject_cast<QMenu *>(widget))
            retranslateText(widget, "i18n.zh.title", menu->title(),
                            [menu](const QString &text)
                            { menu->setTitle(text); });

        if (auto *tabs = qobject_cast<QTabWidget *>(widget))
        {
            for (int i = 0; i < tabs->count(); ++i)
            {
                QWidget *page = tabs->widget(i);
                const QByteArray key = page != nullptr
                                           ? QByteArray("i18n.zh.tab")
                                           : QByteArray("i18n.zh.tab.") + QByteArray::number(i);
                retranslateText(page != nullptr ? page : tabs, key.constData(), tabs->tabText(i),
                                [tabs, i](const QString &text)
                                { tabs->setTabText(i, text); });
            }
        }

        if (auto *combo = qobject_cast<QComboBox *>(widget))
        {
            for (int i = 0; i < combo->count(); ++i)
            {
                const QString current = combo->itemText(i);
                if (gLanguage == QStringLiteral("en"))
                {
                    if (!combo->itemData(i, kSourceRole).isValid())
                        combo->setItemData(i, current, kSourceRole);
                    combo->setItemText(i, toEnglish(current));
                }
                else
                {
                    const QVariant source = combo->itemData(i, kSourceRole);
                    if (source.isValid())
                    {
                        combo->setItemText(i, source.toString());
                    }
                    else
                    {
                        const QString chinese = toChinese(current);
                        combo->setItemData(i, chinese, kSourceRole);
                        combo->setItemText(i, chinese);
                    }
                }
            }
        }

        if (auto *edit = qobject_cast<QLineEdit *>(widget))
            retranslateText(widget, "i18n.zh.placeholder", edit->placeholderText(),
                            [edit](const QString &text)
                            { edit->setPlaceholderText(text); });

        retranslateText(widget, "i18n.zh.tooltip", widget->toolTip(),
                        [widget](const QString &text)
                        { widget->setToolTip(text); });
        if (!widget->windowTitle().isEmpty())
            retranslateText(widget, "i18n.zh.window", widget->windowTitle(),
                            [widget](const QString &text)
                            { widget->setWindowTitle(text); });

        for (QAction *action : widget->findChildren<QAction *>(Qt::FindDirectChildrenOnly))
            retranslateAction(action);
        for (QObject *child : widget->children())
        {
            if (auto *childWidget = qobject_cast<QWidget *>(child))
                retranslateWidget(childWidget);
        }
        widget->update();
    }
}

void beamedge::client::I18n::initialize(const QString &languageOverride)
{
    QString language = languageOverride.trimmed().toLower();
    if (language != QStringLiteral("zh") && language != QStringLiteral("en"))
        language = QSettings().value(QStringLiteral("ui/language"), QStringLiteral("zh")).toString();
    gLanguage = language == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("zh");
    if (gLanguage == QStringLiteral("en"))
        loadEnglish();
}

bool beamedge::client::I18n::english()
{
    return gLanguage == QStringLiteral("en");
}

QString beamedge::client::I18n::language()
{
    return gLanguage;
}

void beamedge::client::I18n::saveLanguage(const QString &language)
{
    const QString normalized = language == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("zh");
    QSettings().setValue(QStringLiteral("ui/language"), normalized);
}

void beamedge::client::I18n::setLanguageChangedCallback(LanguageChangedCallback callback)
{
    gChangedCallback = std::move(callback);
}

void beamedge::client::I18n::setLanguage(const QString &language)
{
    const QString normalized = language == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("zh");
    const bool changed = normalized != gLanguage;
    gLanguage = normalized;
    saveLanguage(normalized);
    if (!changed)
        return;
    if (gLanguage == QStringLiteral("en"))
        loadEnglish();
    for (QWidget *widget : QApplication::topLevelWidgets())
        retranslateWidget(widget);
    if (gChangedCallback)
        gChangedCallback();
}

QString beamedge::client::I18n::text(const char *source)
{
    const QString chinese = QString::fromUtf8(source);
    if (gLanguage != QStringLiteral("en"))
        return chinese;
    loadEnglish();
    return gEnglish.value(chinese, chinese);
}

QString beamedge::client::I18n::text(const QString &source)
{
    if (gLanguage != QStringLiteral("en"))
        return source;
    loadEnglish();
    return gEnglish.value(source, source);
}

QString beamedge::client::I18n::englishText(const char *source)
{
    loadEnglish();
    const QString chinese = QString::fromUtf8(source);
    return gEnglish.value(chinese, chinese);
}

QString beamedge::client::I18n::englishText(const QString &source)
{
    loadEnglish();
    return gEnglish.value(source, source);
}
