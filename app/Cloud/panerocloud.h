/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUD_H
#define PANEROCLOUD_H

#include <memory>

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <KConfigCore/KSharedConfig>

class PaneroSystemCloud;
class QWidget;

/// Sidebar entries for desktop-mounted cloud drives and saved KIO servers.
class PaneroCloud : public QObject
{
    Q_OBJECT
public:
    struct Entry {
        QString id;
        QString label;
        QUrl url;
        bool isServer() const { return id.startsWith(QLatin1String("server:")); }
    };

    static PaneroCloud *instance();

    void setConfig(KSharedConfigPtr config);
    QList<Entry> entries() const;
    Entry entry(const QString &id) const;

    Entry addServer(const QUrl &url, const QString &label);
    bool removeEntry(const Entry &entry);
    void confirmAndRemove(QWidget *parent, const Entry &entry);

signals:
    void entriesChanged();

private:
    explicit PaneroCloud(QObject *parent);
    ~PaneroCloud() override;

    KSharedConfigPtr m_config;
#ifdef Q_OS_LINUX
    std::unique_ptr<PaneroSystemCloud> m_systemCloud;
#endif
};

#endif // PANEROCLOUD_H
