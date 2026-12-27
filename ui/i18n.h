#ifndef BEAMEDGE_CLIENT_I18N_H
#define BEAMEDGE_CLIENT_I18N_H

#include <functional>
#include <QString>

namespace beamedge
{
    namespace client
    {
        class I18n
        {
        public:
            using LanguageChangedCallback = std::function<void()>;

            static void initialize(const QString &languageOverride = QString());
            static bool english();
            static QString language();
            static void saveLanguage(const QString &language);
            static void setLanguage(const QString &language);
            static void setLanguageChangedCallback(LanguageChangedCallback callback);
            static QString text(const char *source);
            static QString text(const QString &source);
            static QString englishText(const char *source);
            static QString englishText(const QString &source);
        };
    }
}

/** Translate a UTF-8 UI string using the current interface language. */
inline QString I18N(const char *source)
{
    return beamedge::client::I18n::text(source);
}

/**
 * English-only text for diagnostic log messages.
 *
 * Requirement: software logs (the UI log panel, rotating client log files, and
 * Qt diagnostic messages) must contain English only; Chinese text is not
 * allowed. Never pass Chinese UI strings or localized I18N() text directly to
 * logMessage(), qInfo(), qWarning(), or other log sinks.
 */
inline QString LOG(const char *source)
{
    return beamedge::client::I18n::englishText(source);
}

#endif
