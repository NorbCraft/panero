/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroaddclouddialog.h"
#include "../Dialogs/paneromessage.h"
#include "panerocloudrevoke.h"
#include "panerocloudsetup.h"
#include "panerocloudutils.h"
#include "panerooffline.h"
#include "panerorclone.h"
#include "panerosecretstore.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QProcessEnvironment>
#include <QHash>
#include <QJsonObject>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QVBoxLayout>

#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KMessageBox>
#include <KWidgetsAddons/KMessageWidget>

namespace
{
void setRowVisible(QFormLayout *form, QWidget *field, bool visible)
{
    // QFormLayout::setRowVisible() is Qt 6.4+
    if (QWidget *label = form->labelForField(field))
        label->setVisible(visible);
    field->setVisible(visible);
}

QIcon iconFor(const QStringList &names)
{
    for (const QString &n : names) {
        if (QIcon::hasThemeIcon(n))
            return QIcon::fromTheme(n);
    }
    return QIcon::fromTheme(QStringLiteral("folder-cloud"), QIcon::fromTheme(QStringLiteral("folder-remote")));
}

QString toHtml(const QString &text)
{
    return text.toHtmlEscaped().replace(QLatin1Char('\n'), QLatin1String("<br>"));
}

/**
 * Holds [::1]:53682 during a sign-in and forwards every request to rclone's
 * helper on 127.0.0.1:53682. Providers that redirect to "localhost" (pCloud)
 * may make the browser try ::1 first; while Panero holds that address no other
 * program can listen there and catch the sign-in code.
 */
class LoopbackRedirector : public QObject
{
public:
    explicit LoopbackRedirector(QObject *parent)
        : QObject(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *s = m_server.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [s]() {
                    if (!s->canReadLine())
                        return;
                    const QByteArray line = s->readLine(8192).trimmed(); // "GET /path?query HTTP/1.1"
                    const QList<QByteArray> parts = line.split(' ');
                    QByteArray target = parts.size() >= 2 ? parts.at(1) : QByteArray("/");
                    if (!target.startsWith('/') || target.contains('\r') || target.contains('\n'))
                        target = "/";
                    s->write("HTTP/1.1 307 Temporary Redirect\r\nLocation: http://127.0.0.1:"
                             + QByteArray::number(PaneroCloudSetup::CALLBACK_PORT) + target
                             + "\r\nContent-Length: 0\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        // without IPv6 the address does not exist and the browser cannot use it either
        m_taken = !m_server.listen(QHostAddress::LocalHostIPv6, PaneroCloudSetup::CALLBACK_PORT)
            && m_server.serverError() == QAbstractSocket::AddressInUseError;
    }

    /// Another program holds [::1]:53682: the sign-in must not start.
    bool taken() const { return m_taken; }

private:
    bool m_taken = false;
    QTcpServer m_server;
};

/// "Sign in in your browser" step of OAuth services: runs `rclone config create`.
class SignInDialog : public QDialog
{
public:
    SignInDialog(const QString &service, const QString &type, const QStringList &args, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(i18n("Sign in to %1", service));
        setModal(true);
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel(i18n("<b>Sign in to %1 in your browser…</b>", service.toHtmlEscaped()), this));
        auto *text = new QLabel(i18n("Your web browser opens the sign-in page of %1. Check that the address in the browser belongs to %1, "
                                     "sign in there and allow access, then come back here: Panero continues by itself. Panero never sees "
                                     "your password.",
                                     service.toHtmlEscaped()),
                                this);
        text->setWordWrap(true);
        layout->addWidget(text);
        m_open = new QPushButton(QIcon::fromTheme(QStringLiteral("internet-web-browser")), i18n("Open the sign-in page"), this);
        m_open->setEnabled(false);
        m_open->setToolTip(i18n("Use this if your browser did not open by itself."));
        auto *row = new QHBoxLayout;
        row->addWidget(m_open);
        row->addStretch();
        layout->addLayout(row);
        m_status = new QLabel(i18n("Starting…"), this);
        m_status->setWordWrap(true);
        layout->addWidget(m_status);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        setMinimumWidth(480);

        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(m_open, &QPushButton::clicked, this, [this]() {
            QDesktopServices::openUrl(m_authUrl);
        });

        auto *redirector = new LoopbackRedirector(this);
        if (redirector->taken()) {
            m_finished = true;
            m_error = i18n("Another program is using the sign-in port %1 on this computer (::1). Close it and try again.",
                           QString::number(PaneroCloudSetup::CALLBACK_PORT));
            QMetaObject::invokeMethod(this, [this]() { QDialog::reject(); }, Qt::QueuedConnection);
            return;
        }
        PaneroRclone::prepare(m_process, args);
        // stdout carries rclone's progress messages and, at the end, the new
        // configuration: only failure lines are looked at, nothing is kept
        connect(&m_process, &QProcess::readyReadStandardOutput, this, [this, type]() {
            QByteArray chunk = m_process.readAllStandardOutput();
            const bool stuck = m_watcher.feed(chunk);
            PaneroSecretStore::wipe(chunk);
            if (stuck && !m_finished) {
                m_error = i18n("The sign-in worked, but rclone could not set up the drive:\n\n%1", m_watcher.error());
                stop();
                if (type == QLatin1String("onedrive") && m_gotCode) {
                    // rclone has already stored the sign-in; it only took a drive
                    // from Microsoft's list that cannot be opened. The caller
                    // switches the remote to the account's main drive.
                    m_driveRecovery = true;
                    accept();
                    return;
                }
                QDialog::reject();
            }
        });
        connect(&m_process, &QProcess::readyReadStandardError, this, [this]() {
            m_stderr += QString::fromUtf8(m_process.readAllStandardError());
            if (m_authUrl.isEmpty()) {
                m_authUrl = PaneroCloudUtils::parseAuthUrl(m_stderr);
                if (m_authUrl.isValid()) {
                    m_open->setEnabled(true);
                    m_status->setText(i18n("Waiting for the sign-in to finish…"));
                }
            }
            if (!m_gotCode && m_stderr.contains(QLatin1String("Got code"))) {
                // the browser part is done; rclone's helper has closed
                m_gotCode = true;
                m_open->setEnabled(false);
                m_status->setText(i18n("Signed in. Finishing the setup…"));
                m_finishTimer.start();
            }
        });
        connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus status) {
            m_finished = true;
            m_stderr += QString::fromUtf8(m_process.readAllStandardError());
            if (status == QProcess::NormalExit && code == 0) {
                accept();
                return;
            }
            if (m_stderr.contains(QLatin1String("Auth state doesn't match")))
                m_error = i18n("The sign-in was stopped because Panero's sign-in helper received a request that did not come from the "
                               "provider. A web page may have tried to interfere. Close unknown browser tabs and try again.");
            else if (m_stderr.contains(QLatin1String("invalid hostname")))
                m_error = i18n("The sign-in was stopped because it named an unexpected server. Try again; if it happens again, do "
                               "not continue.");
            else
                m_error = PaneroCloudUtils::rcloneErrorSummary(m_stderr, 2);
            if (m_error.isEmpty())
                m_error = i18n("rclone ended with exit code %1.", code);
            QDialog::reject();
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart)
                return;
            m_finished = true;
            m_error = i18n("rclone could not be started.");
            QDialog::reject();
        });
        m_process.start();
        m_process.closeWriteChannel(); // rclone never needs input here

        // after the browser step rclone must finish within a few minutes
        m_finishTimer.setSingleShot(true);
        m_finishTimer.setInterval(3 * 60 * 1000);
        connect(&m_finishTimer, &QTimer::timeout, this, [this]() {
            m_error = i18n("The sign-in worked, but rclone did not finish the setup in time.");
            if (!m_watcher.error().isEmpty())
                m_error += QLatin1String("\n\n") + m_watcher.error();
            stop();
            QDialog::reject();
        });
    }

    ~SignInDialog() override
    {
        stop();
        PaneroSecretStore::wipe(m_stderr);
        m_watcher.clear();
    }

    QString error() const { return m_error; }
    bool cancelled() const { return m_cancelled; }
    /// OneDrive: signed in, but rclone's drive choice failed (see above).
    bool driveRecovery() const { return m_driveRecovery; }

    void reject() override
    {
        if (!m_finished) {
            m_cancelled = true;
            stop();
        }
        QDialog::reject();
    }

private:
    void stop()
    {
        if (m_process.state() == QProcess::NotRunning)
            return;
        m_finished = true;
        m_process.disconnect(this);
        m_process.terminate();
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
    }

    QProcess m_process;
    QPushButton *m_open;
    QLabel *m_status;
    QUrl m_authUrl;
    QString m_stderr;
    QString m_error;
    bool m_finished = false;
    bool m_cancelled = false;
    bool m_gotCode = false;
    bool m_driveRecovery = false;
    PaneroCloudSetup::SetupOutputWatcher m_watcher;
    QTimer m_finishTimer;
};
} // namespace

QList<PaneroAddCloudDialog::Provider> PaneroAddCloudDialog::providers()
{
    return {
        {QStringLiteral("drive"), i18n("Google Drive"), {QStringLiteral("goa-account-google"), QStringLiteral("folder-gdrive"), QStringLiteral("google-drive")}, Kind::OAuth},
        {QStringLiteral("onedrive"), i18n("OneDrive"), {QStringLiteral("goa-account-ms365"), QStringLiteral("goa-account-microsoft"), QStringLiteral("folder-onedrive"), QStringLiteral("onedrive")}, Kind::OAuth},
        {QStringLiteral("dropbox"), i18n("Dropbox"), {QStringLiteral("dropbox"), QStringLiteral("folder-dropbox")}, Kind::OAuth},
        {QStringLiteral("pcloud"), i18n("pCloud"), {QStringLiteral("pcloud"), QStringLiteral("folder-cloud")}, Kind::OAuth},
        {QStringLiteral("box"), i18n("Box"), {QStringLiteral("folder-cloud")}, Kind::OAuth},
        {QStringLiteral("webdav"), i18n("Nextcloud / WebDAV"), {QStringLiteral("goa-account-owncloud"), QStringLiteral("nextcloud"), QStringLiteral("folder-cloud")}, Kind::WebDav},
        {QString(), i18n("Import from rclone…"), {QStringLiteral("document-import")}, Kind::Import},
        {QString(), i18n("Other services…"), {QStringLiteral("utilities-terminal")}, Kind::Other},
    };
}

PaneroAddCloudDialog::PaneroAddCloudDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Add Cloud"));
    auto *outer = new QVBoxLayout(this);
    auto *main = new QHBoxLayout;
    outer->addLayout(main, 1);

    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(32, 32));
    m_list->setSpacing(2);
    m_providers = providers();
    for (const Provider &p : qAsConst(m_providers)) {
        const QIcon icon = p.type == QLatin1String("drive") || p.type == QLatin1String("onedrive") ? PaneroCloud::iconForType(p.type) : iconFor(p.icons);
        auto *item = new QListWidgetItem(icon, p.title, m_list);
        item->setData(Qt::UserRole, p.type);
    }
    // as wide as the longest name, also with a large font
    m_list->setFixedWidth(qMax(210, m_list->sizeHintForColumn(0) + 2 * (m_list->frameWidth() + m_list->spacing()) + 8));
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    main->addWidget(m_list);

    auto *right = new QVBoxLayout;
    main->addLayout(right, 1);
    m_description = new QLabel(this);
    m_description->setWordWrap(true);
    m_description->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_description->setMinimumWidth(420);
    m_description->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    right->addWidget(m_description);

    m_form = new QFormLayout;
    m_name = new QLineEdit(this);
    m_nameHint = new QLabel(this);
    QFont small = m_nameHint->font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    m_nameHint->setFont(small);
    m_nameHint->setEnabled(false);
    m_vendor = new QComboBox(this);
    m_vendor->addItem(i18n("Nextcloud"), QStringLiteral("nextcloud"));
    m_vendor->addItem(i18n("ownCloud"), QStringLiteral("owncloud"));
    m_vendor->addItem(i18n("Other WebDAV server"), QStringLiteral("other"));
    m_url = new QLineEdit(this);
    m_url->setPlaceholderText(QStringLiteral("https://cloud.example.com"));
    connect(m_url, &QLineEdit::editingFinished, this, &PaneroAddCloudDialog::takeSignInFromAddress);
    m_user = new QLineEdit(this);
    m_password = new QLineEdit(this);
    m_password->setEchoMode(QLineEdit::Password);
    m_readOnly = new QCheckBox(i18n("Read-only access (browse and download only)"), this);
    m_shared = new QCheckBox(i18n("Also files others shared with me"), this);
    m_ownClient = new QCheckBox(i18n("Use my own Google client ID (much faster)"), this);
    m_ownClient->setToolTip(i18n("Google limits the shared client ID that rclone uses for everyone, which makes Google Drive slow, "
                                 "and is retiring it during 2026."));
    m_clientId = new QLineEdit(this);
    m_clientId->setPlaceholderText(QStringLiteral("123456789012-abc...apps.googleusercontent.com"));
    m_clientSecret = new QLineEdit(this);
    m_clientSecret->setEchoMode(QLineEdit::Password);
    m_clientSecret->setPlaceholderText(QStringLiteral("GOCSPX-..."));
    m_ownClientHelp = new QLabel(this);
    m_ownClientHelp->setWordWrap(true);
    m_ownClientHelp->setOpenExternalLinks(true);
    m_form->addRow(i18n("Name:"), m_name);
    m_form->addRow(QString(), m_nameHint);
    m_form->addRow(i18n("Server type:"), m_vendor);
    m_form->addRow(i18n("Address:"), m_url);
    m_form->addRow(i18n("User name:"), m_user);
    m_form->addRow(i18n("App password:"), m_password);
    m_form->addRow(QString(), m_readOnly);
    m_form->addRow(QString(), m_shared);
    m_form->addRow(QString(), m_ownClient);
    m_form->addRow(i18n("Client ID:"), m_clientId);
    m_form->addRow(i18n("Client secret:"), m_clientSecret);
    m_form->addRow(QString(), m_ownClientHelp);
    right->addLayout(m_form);

    m_importList = new QListWidget(this);
    m_importList->setMinimumHeight(90);
    right->addWidget(m_importList);
    m_importDelete = new QCheckBox(i18n("Delete the imported entries from the old, unencrypted file"), this);
    m_importDelete->setChecked(true);
    right->addWidget(m_importDelete);
    m_terminal = new QPushButton(QIcon::fromTheme(QStringLiteral("utilities-terminal")), i18n("Open rclone Setup in a Terminal"), this);
    right->addWidget(m_terminal, 0, Qt::AlignLeft);
    right->addStretch();

    m_error = new KMessageWidget(this);
    m_error->setMessageType(KMessageWidget::Error);
    m_error->setWordWrap(true);
    m_error->setCloseButtonVisible(false);
    m_error->hide();
    right->addWidget(m_error);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttons->button(QDialogButtonBox::Ok)->setIcon(QIcon::fromTheme(QStringLiteral("network-connect")));
    outer->addWidget(m_buttons);

    connect(m_buttons, &QDialogButtonBox::accepted, this, &PaneroAddCloudDialog::connectClicked);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QListWidget::currentRowChanged, this, &PaneroAddCloudDialog::providerChanged);
    connect(m_name, &QLineEdit::textEdited, this, &PaneroAddCloudDialog::nameEdited);
    for (QLineEdit *e : {m_name, m_url, m_user, m_password})
        connect(e, &QLineEdit::textChanged, this, &PaneroAddCloudDialog::updateState);
    connect(m_readOnly, &QCheckBox::toggled, this, &PaneroAddCloudDialog::providerChanged);
    connect(m_shared, &QCheckBox::toggled, this, &PaneroAddCloudDialog::providerChanged);
    connect(m_ownClient, &QCheckBox::toggled, this, &PaneroAddCloudDialog::providerChanged);
    for (QLineEdit *e : {m_clientId, m_clientSecret})
        connect(e, &QLineEdit::textChanged, this, &PaneroAddCloudDialog::updateState);
    connect(m_importList, &QListWidget::itemChanged, this, &PaneroAddCloudDialog::updateState);
    connect(m_terminal, &QPushButton::clicked, this, &PaneroAddCloudDialog::openInteractiveSetup);

    m_list->setCurrentRow(0);
    resize(780, 540);
}

PaneroAddCloudDialog::Provider PaneroAddCloudDialog::currentProvider() const
{
    const int row = m_list->currentRow();
    return m_providers.value(row < 0 ? 0 : row);
}

QString PaneroAddCloudDialog::suggestedName(const QString &title) const
{
    const QStringList existing = PaneroCloud::instance()->remoteNames();
    QString name = title;
    for (int i = 2; existing.contains(PaneroCloudUtils::sanitizeRemoteName(name)); ++i)
        name = title + QLatin1Char(' ') + QString::number(i);
    return name;
}

static QString googleClientHelp()
{
    return i18n("<small>Create it once in Google's console (about 10 minutes, free): a project, the Google Drive API, an "
                "OAuth client of type <i>Desktop app</i>. Step by step: "
                "<a href=\"https://rclone.org/drive/#making-your-own-client-id\">rclone.org/drive/#making-your-own-client-id</a>. "
                "The secret is stored encrypted like your sign-in.</small>");
}

bool PaneroAddCloudDialog::useOwnGoogleClient(QWidget *parent, const PaneroCloud::Entry &entry)
{
    if (!entry.isRclone() || entry.rcloneType != QLatin1String("drive"))
        return false;
    QDialog ask(parent);
    ask.setWindowTitle(i18n("Use Own Google Client ID"));
    auto *layout = new QVBoxLayout(&ask);
    auto *intro = new QLabel(i18n("<p>Google limits the client ID that rclone shares with everyone, so <b>%1</b> is slow "
                                  "(Google answers \"quota exceeded\" and rclone has to wait). It is also being retired during "
                                  "2026. With your own client ID Google Drive is fast.</p><p>After this you sign in to Google "
                                  "once more in your browser. Your files are not touched.</p>",
                                  entry.label.toHtmlEscaped()),
                             &ask);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto *form = new QFormLayout;
    auto *id = new QLineEdit(&ask);
    id->setPlaceholderText(QStringLiteral("123456789012-abc...apps.googleusercontent.com"));
    auto *secret = new QLineEdit(&ask);
    secret->setEchoMode(QLineEdit::Password);
    secret->setPlaceholderText(QStringLiteral("GOCSPX-..."));
    form->addRow(i18n("Client ID:"), id);
    form->addRow(i18n("Client secret:"), secret);
    layout->addLayout(form);
    auto *help = new QLabel(googleClientHelp(), &ask);
    help->setWordWrap(true);
    help->setOpenExternalLinks(true);
    layout->addWidget(help);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &ask);
    buttons->button(QDialogButtonBox::Ok)->setText(i18n("Sign In"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    layout->addWidget(buttons);
    const auto check = [id, secret, buttons]() {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(PaneroCloudSetup::validGoogleClientId(id->text().trimmed())
                                                          && PaneroCloudSetup::validGoogleClientSecret(secret->text().trimmed()));
    };
    QObject::connect(id, &QLineEdit::textChanged, &ask, check);
    QObject::connect(secret, &QLineEdit::textChanged, &ask, check);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &ask, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &ask, &QDialog::reject);
    ask.setMinimumWidth(520);
    if (ask.exec() != QDialog::Accepted)
        return false;

    QString why;
    if (!PaneroCloudSetup::callbackPortFree(&why)) {
        PaneroMessage::error(parent, why);
        return false;
    }
    auto *cloud = PaneroCloud::instance();
    const bool wasMounted = cloud->isMounted(entry.id);
    if (wasMounted)
        cloud->unmount(entry.id);
    const QString clientId = id->text().trimmed();
    QString error;
    // the client first (the secret only through rclone's private socket; the
    // current sign-in key stays until the new sign-in replaces it)
    bool ok = PaneroCloudSetup::setRemoteOptionsPrivately(
        entry.rcloneRemote, QJsonObject{{QStringLiteral("client_id"), clientId}, {QStringLiteral("client_secret"), secret->text().trimmed()}}, &error);
    if (ok) {
        // a new sign-in with the new client: the old key belongs to the shared client
        SignInDialog dlg(QStringLiteral("Google Drive"), entry.rcloneType,
                         {QStringLiteral("config"), QStringLiteral("update"), entry.rcloneRemote, QStringLiteral("client_id=") + clientId}, parent);
        ok = dlg.exec() == QDialog::Accepted;
        if (!ok)
            error = dlg.cancelled() ? QString() : dlg.error();
    }
    if (ok)
        ok = PaneroCloudSetup::verifyRemote(entry.rcloneRemote, &error);
    if (!ok) {
        // back to the shared client (the old sign-in key works with it)
        PaneroCloudSetup::setRemoteOptionsPrivately(entry.rcloneRemote,
                                                    QJsonObject{{QStringLiteral("client_id"), QString()}, {QStringLiteral("client_secret"), QString()}},
                                                    nullptr);
        if (!error.isEmpty())
            PaneroMessage::error(parent, i18n("Google Drive still uses the shared client ID: %1", error));
    }
    if (wasMounted)
        cloud->mount(cloud->entry(entry.id));
    return ok;
}

void PaneroAddCloudDialog::providerChanged()
{
    const Provider p = currentProvider();
    m_error->animatedHide();
    const bool named = p.kind == Kind::OAuth || p.kind == Kind::WebDav;
    const bool scoped = p.type == QLatin1String("drive") || p.type == QLatin1String("onedrive");
    switch (p.kind) {
    case Kind::OAuth:
        m_description->setText(i18n("<p><b>%1</b></p><p>Click <b>Sign In</b> and sign in to your %1 account in your web browser. "
                                    "Panero never sees your password; it receives a sign-in key that is stored encrypted, unlocked by "
                                    "your desktop keyring.</p><p>%2</p>",
                                    p.title.toHtmlEscaped(),
                                    PaneroCloudSetup::accessDescription(p.type, scoped && m_readOnly->isChecked(),
                                                                        p.type == QLatin1String("onedrive") && m_shared->isChecked())));
        break;
    case Kind::WebDav:
        m_description->setText(i18n("<p><b>Nextcloud / WebDAV</b></p><p>Enter the address of your server, for example "
                                    "<tt>https://cloud.example.com</tt>. Use an <b>app password</b> (Nextcloud: Settings &gt; Security "
                                    "&gt; Devices &amp; sessions), not your account password: it can be revoked for this computer alone. "
                                    "It is stored encrypted, unlocked by your desktop keyring.</p>"));
        break;
    case Kind::Import:
        m_description->setText(i18n("<p><b>Import from rclone</b></p><p>Moves remotes from your own rclone configuration (%1) into "
                                    "Panero's encrypted storage. Disconnect your cloud drives first.</p>",
                                    PaneroCloudUtils::userRcloneConfigPath().toHtmlEscaped()));
        loadImportList();
        break;
    case Kind::Other:
        m_description->setText(i18n("<p><b>Other services</b></p><p>rclone supports about 70 services (Amazon S3, Backblaze B2, "
                                    "Jottacloud, SFTP and many more). The button opens rclone's interactive setup in a terminal; what "
                                    "you set up there is stored in Panero's encrypted storage and appears in the Cloud section.</p>"
                                    "<p>Avoid options that ask for your main account password where the service offers app passwords "
                                    "or tokens. Do not use the menu entry that sets or removes the configuration password: Panero "
                                    "manages it through your keyring.</p>"));
        break;
    }

    // word-wrapped rich text: reserve its full height so the form never covers it
    const int textWidth = qMax(m_description->width(), m_description->minimumWidth());
    m_description->setFixedHeight(m_description->heightForWidth(textWidth));

    setRowVisible(m_form, m_name, named);
    setRowVisible(m_form, m_nameHint, named);
    setRowVisible(m_form, m_vendor, p.kind == Kind::WebDav);
    setRowVisible(m_form, m_url, p.kind == Kind::WebDav);
    setRowVisible(m_form, m_user, p.kind == Kind::WebDav);
    setRowVisible(m_form, m_password, p.kind == Kind::WebDav);
    setRowVisible(m_form, m_readOnly, p.kind == Kind::OAuth && scoped);
    setRowVisible(m_form, m_shared, p.type == QLatin1String("onedrive"));
    const bool drive = p.type == QLatin1String("drive");
    setRowVisible(m_form, m_ownClient, drive);
    setRowVisible(m_form, m_clientId, drive && m_ownClient->isChecked());
    setRowVisible(m_form, m_clientSecret, drive && m_ownClient->isChecked());
    setRowVisible(m_form, m_ownClientHelp, drive && m_ownClient->isChecked());
    m_ownClientHelp->setText(googleClientHelp());
    m_importList->setVisible(p.kind == Kind::Import);
    m_importDelete->setVisible(p.kind == Kind::Import);
    m_terminal->setVisible(p.kind == Kind::Other);
    if (!m_nameEdited && named)
        m_name->setText(suggestedName(p.title));
    QPushButton *ok = m_buttons->button(QDialogButtonBox::Ok);
    ok->setVisible(p.kind != Kind::Other);
    ok->setText(p.kind == Kind::OAuth ? i18n("Sign In…") : p.kind == Kind::Import ? i18n("Import") : i18n("Connect"));
    m_buttons->button(QDialogButtonBox::Cancel)->setText(p.kind == Kind::Other ? i18n("Close") : i18n("Cancel"));
    updateState();
}

void PaneroAddCloudDialog::nameEdited()
{
    m_nameEdited = !m_name->text().isEmpty();
}

void PaneroAddCloudDialog::updateState()
{
    const Provider p = currentProvider();
    bool ok = true;
    if (p.kind == Kind::Import) {
        int checked = 0;
        for (int i = 0; i < m_importList->count(); ++i)
            checked += m_importList->item(i)->checkState() == Qt::Checked ? 1 : 0;
        ok = checked > 0;
    } else {
        const QString remote = PaneroCloudUtils::sanitizeRemoteName(m_name->text());
        const bool exists = PaneroCloud::instance()->remoteNames().contains(remote);
        if (m_name->text().trimmed().isEmpty())
            m_nameHint->setText(QString());
        else if (exists)
            m_nameHint->setText(i18n("A cloud drive named \"%1\" already exists.", remote));
        else
            m_nameHint->setText(remote == m_name->text().trimmed() ? QString() : i18n("rclone knows it as %1.", remote));
        ok = !m_name->text().trimmed().isEmpty() && !exists;
        if (p.kind == Kind::WebDav)
            ok = ok && !m_url->text().trimmed().isEmpty() && !m_user->text().trimmed().isEmpty() && !m_password->text().isEmpty();
        if (p.type == QLatin1String("drive") && m_ownClient->isChecked())
            ok = ok && PaneroCloudSetup::validGoogleClientId(m_clientId->text().trimmed())
                && PaneroCloudSetup::validGoogleClientSecret(m_clientSecret->text().trimmed());
    }
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}

void PaneroAddCloudDialog::loadImportList()
{
    m_importList->clear();
    QString problem;
    if (!PaneroRclone::usable(&problem)) {
        m_importList->addItem(problem);
        return;
    }
    QString error;
    const auto remotes = PaneroCloudSetup::listUserRemotes(&error);
    if (remotes.isEmpty()) {
        auto *item = new QListWidgetItem(error.isEmpty() ? i18n("Your rclone configuration has no remotes.") : error, m_importList);
        item->setFlags(Qt::NoItemFlags);
        return;
    }
    for (const auto &r : remotes) {
        auto *item = new QListWidgetItem(QStringLiteral("%1  (%2)").arg(r.name, r.type), m_importList);
        item->setData(Qt::UserRole, r.name);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
    }
}

bool PaneroAddCloudDialog::createRemote(const Provider &p, const QString &remote, QString *error)
{
    if (p.kind == Kind::OAuth) {
        QString why;
        if (!PaneroCloudSetup::callbackPortFree(&why)) {
            if (error)
                *error = why;
            return false;
        }
        const bool scoped = p.type == QLatin1String("drive") || p.type == QLatin1String("onedrive");
        QStringList args{QStringLiteral("config"), QStringLiteral("create"), remote, p.type};
        args << PaneroCloudSetup::oauthOptions(p.type, scoped && m_readOnly->isChecked(), m_shared->isChecked());
        // own Google client: the ID is public; the secret goes only through
        // rclone's private socket into the encrypted configuration, never into
        // a command line or an environment
        const bool ownClient = p.type == QLatin1String("drive") && m_ownClient->isChecked();
        if (ownClient) {
            const QString clientId = m_clientId->text().trimmed();
            QByteArray err;
            PaneroRclone::run(args + QStringList{QStringLiteral("client_id=") + clientId, QStringLiteral("config_refresh_token=false"),
                                                 QStringLiteral("--non-interactive")},
                              nullptr, &err, 30000);
            if (!PaneroCloudSetup::setRemoteOptionsPrivately(remote, QJsonObject{{QStringLiteral("client_secret"), m_clientSecret->text().trimmed()}},
                                                             error)) {
                PaneroCloudSetup::deleteRemote(remote);
                return false;
            }
            // the sign-in: rclone reads the client from its configuration
            args = QStringList{QStringLiteral("config"), QStringLiteral("update"), remote, QStringLiteral("client_id=") + clientId};
        }
        SignInDialog dlg(p.title, p.type, args, this);
        m_driveRecovery = false;
        m_setupError.clear();
        if (dlg.exec() == QDialog::Accepted) {
            m_driveRecovery = dlg.driveRecovery();
            m_setupError = dlg.error();
            return true;
        }
        if (error)
            *error = dlg.cancelled() ? QString() : dlg.error();
        if (ownClient)
            PaneroCloudSetup::deleteRemote(remote);
        return false;
    }
    takeSignInFromAddress();
    const QString vendor = m_vendor->currentData().toString();
    const QString address = PaneroCloudSetup::webDavAddress(m_url->text(), vendor, m_user->text());
    const QUrl url(address);
    if (url.scheme() != QLatin1String("https") && url.host() != QLatin1String("localhost") && url.host() != QLatin1String("127.0.0.1")) {
        const auto answer = PaneroMessage::warningTwoActions(
            this, i18n("<p>The address <b>%1</b> is not encrypted (http). Your password would travel over the network readably.</p>"
                       "<p>Use an https address if your server has one.</p>", address.toHtmlEscaped()),
            i18n("Unencrypted Connection"), KGuiItem(i18n("Connect Anyway"), QStringLiteral("security-low")), KStandardGuiItem::cancel());
        if (answer != KMessageBox::PrimaryAction) {
            if (error)
                error->clear();
            return false;
        }
    }
    QString password = m_password->text();
    const bool ok = PaneroCloudSetup::createWebDavRemote(remote, address, vendor, m_user->text(), password, error);
    PaneroSecretStore::wipe(password);
    if (ok)
        m_password->clear();
    return ok;
}

void PaneroAddCloudDialog::takeSignInFromAddress()
{
    QString user, password;
    const QString address = PaneroCloudUtils::withoutSignIn(m_url->text(), &user, &password);
    if (address == m_url->text())
        return;
    m_url->setText(address);
    if (!user.isEmpty())
        m_user->setText(user);
    if (!password.isEmpty())
        m_password->setText(password);
    PaneroSecretStore::wipe(password);
}

bool PaneroAddCloudDialog::runImport()
{
    QStringList names;
    for (int i = 0; i < m_importList->count(); ++i) {
        if (m_importList->item(i)->checkState() == Qt::Checked)
            names << m_importList->item(i)->data(Qt::UserRole).toString();
    }
    PaneroCloud *cloud = PaneroCloud::instance();
    if (!cloud->mountDirs().isEmpty()) {
        const auto answer = PaneroMessage::questionTwoActions(this, i18n("Importing disconnects your cloud drives first. Continue?"), i18n("Import"),
                                                            KGuiItem(i18n("Disconnect and Import")), KStandardGuiItem::cancel());
        if (answer != KMessageBox::PrimaryAction)
            return false;
        cloud->unmountAll();
    }
    for (const QString &r : cloud->remoteNames()) {
        if (PaneroOffline::instance()->isBusy(r)) {
            m_error->setText(i18n("Offline files are being synchronized. Try again in a moment."));
            m_error->animatedShow();
            return false;
        }
    }
    QStringList imported, skipped;
    QString error;
    if (!PaneroCloudSetup::importRemotes(names, m_importDelete->isChecked(), &imported, &skipped, &error)) {
        m_error->setText(i18n("Could not import: %1", error));
        m_error->animatedShow();
        return false;
    }
    cloud->refreshNow();
    m_created = cloud->entry(QLatin1String("rclone:") + imported.value(0));
    QString said = i18n("Imported: %1", imported.join(QLatin1String(", ")));
    if (!skipped.isEmpty())
        said += QLatin1String("\n\n")
            + i18n("Not imported: %1. This sign-in names a server that is not pCloud's. It is still in your rclone file.", skipped.join(QLatin1String(", ")));
    PaneroMessage::information(this, said, i18n("Import"));
    return true;
}

void PaneroAddCloudDialog::openInteractiveSetup()
{
    if (!PaneroCloud::instance()->ensureRclone(this))
        return;
    const QStringList cmd = PaneroCloudSetup::interactiveConfigCommand();
    QProcess p;
    p.setProgram(cmd.first());
    p.setArguments(cmd.mid(1));
    p.setProcessEnvironment(PaneroRclone::environment());
    if (!p.startDetached()) {
        PaneroMessage::error(this, i18n("No terminal could be started (x-terminal-emulator)."), i18n("Other Services"));
        return;
    }
    PaneroCloud::instance()->refresh();
}

void PaneroAddCloudDialog::connectClicked()
{
    const Provider p = currentProvider();
    if (p.kind == Kind::Other)
        return;
    m_error->hide();
    PaneroCloud *cloud = PaneroCloud::instance();
    if (!cloud->ensureRclone(this))
        return;
    if (p.kind == Kind::Import) {
        if (runImport())
            accept();
        return;
    }

    cloud->refreshNow();
    const QString label = m_name->text().trimmed();
    const QString remote = PaneroCloudUtils::sanitizeRemoteName(label);
    if (cloud->remoteNames().contains(remote)) {
        updateState();
        return;
    }

    QString error;
    const bool created = createRemote(p, remote, &error);
    cloud->refreshNow();
    const bool listed = cloud->remoteNames().contains(remote);
    if (!created || !listed) {
        if (listed) {
            // half-created by a cancelled or failed sign-in: a token may already exist
            if (p.kind == Kind::OAuth)
                PaneroCloudRevoke::revoke(remote, p.type);
            PaneroCloudSetup::deleteRemote(remote);
        }
        cloud->refreshNow();
        if (!error.isEmpty() || created) {
            m_error->setText(i18n("Could not add %1: %2", p.title, error.isEmpty() ? i18n("unknown error") : error));
            m_error->animatedShow();
        }
        return;
    }

    // the checks below take a few seconds: show that something happens
    QProgressDialog busy(i18n("Setting up %1…", p.title), QString(), 0, 0, this);
    busy.setWindowTitle(i18n("Add Cloud"));
    busy.setWindowModality(Qt::WindowModal);
    busy.setCancelButton(nullptr);
    busy.setMinimumDuration(0);
    busy.show();
    QCoreApplication::processEvents();

    if (p.type == QLatin1String("pcloud") && !PaneroCloudSetup::checkPcloudHost(remote, &error)) {
        busy.close();
        PaneroCloudSetup::deleteRemote(remote); // never send the token to a foreign host, not even to revoke it
        cloud->refreshNow();
        m_error->setText(error);
        m_error->animatedShow();
        return;
    }

    if (p.type == QLatin1String("onedrive")) {
        busy.setLabelText(i18n("Finding your OneDrive…"));
        // rclone takes the first drive Microsoft lists; for some personal
        // accounts that one cannot be opened - use the account's main drive
        QString driveError;
        if (!PaneroCloudRevoke::ensureOneDriveMainDrive(remote, &driveError)) {
            if (m_driveRecovery) {
                busy.close();
                PaneroCloudRevoke::revoke(remote, p.type);
                PaneroCloudSetup::deleteRemote(remote);
                cloud->refreshNow();
                m_error->setText(i18n("Could not add %1: %2", p.title, m_setupError)
                                 + QLatin1String("\n\n") + i18n("Finding the main drive failed too: %1", driveError)
                                 + QLatin1String("\n\n")
                                 + i18n("If this Microsoft account has never used OneDrive, open https://onedrive.live.com once in the "
                                        "browser and try again. For a work or school account, ask whether OneDrive is enabled."));
                m_error->animatedShow();
                return;
            }
            qWarning("OneDrive: could not check the main drive: %s", qPrintable(driveError));
        }
    }

    busy.setLabelText(i18n("Testing the connection to %1…", label));
    QString verifyError;
    const bool verified = PaneroCloudSetup::verifyRemote(remote, &verifyError);
    QString identity, idError;
    if (verified && p.kind == Kind::OAuth) {
        busy.setLabelText(i18n("Checking which account is signed in…"));
        identity = PaneroCloudRevoke::accountIdentity(remote, p.type, &idError);
    }
    busy.close();
    if (!verified) {
        const auto answer = PaneroMessage::warningTwoActions(
            this,
            i18n("<p>Panero could not open %1:</p><p>%2</p>", label.toHtmlEscaped(), toHtml(verifyError))
                + (p.kind == Kind::WebDav ? i18n("<p>Check the address, user name and password.</p>") : QString()),
            i18n("Connection Failed"), KGuiItem(i18n("Remove It"), QStringLiteral("edit-delete")), KGuiItem(i18n("Keep Anyway"), QStringLiteral("dialog-ok")));
        if (answer == KMessageBox::PrimaryAction) {
            if (p.kind == Kind::OAuth)
                PaneroCloudRevoke::revoke(remote, p.type);
            PaneroCloudSetup::deleteRemote(remote);
            cloud->refreshNow();
            return;
        }
    }

    if (p.kind == Kind::OAuth) {
        // show which account was signed in: an account slipped into the sign-in
        // by someone else would receive everything uploaded to this drive
        const QString text = identity.isEmpty()
            ? i18n("<p>Panero could not ask %1 which account is signed in (%2).</p><p>Keep this cloud drive only if you just signed "
                   "in with your own account in the browser.</p>",
                   p.title.toHtmlEscaped(), idError.toHtmlEscaped())
            : i18n("<p>Signed in to %1 as:</p><p><b>%2</b></p><p>Is this your account?</p>", p.title.toHtmlEscaped(),
                   identity.toHtmlEscaped())
                + (identity.contains(QLatin1Char('@')) ? QString()
                                                       : i18n("<p>%1 did not report an e-mail address. Answer Yes only if you just "
                                                              "signed in yourself in the browser.</p>",
                                                              p.title.toHtmlEscaped()));
        const auto answer = PaneroMessage::questionTwoActions(this, text, i18n("Check the Account"),
                                                            KGuiItem(i18n("Yes, Keep It"), QStringLiteral("dialog-ok")),
                                                            KGuiItem(i18n("No, Remove It"), QStringLiteral("edit-delete")));
        if (answer != KMessageBox::PrimaryAction) {
            PaneroCloudRevoke::revoke(remote, p.type);
            PaneroCloudSetup::deleteRemote(remote);
            cloud->refreshNow();
            return;
        }
    }

    PaneroCloud::Entry e = cloud->entry(QLatin1String("rclone:") + remote);
    if (label != remote)
        cloud->setLabel(e, label);
    m_created = cloud->entry(QLatin1String("rclone:") + remote);
    accept();
}
