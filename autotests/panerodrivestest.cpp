/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodrivefilter.h"

#include <QDir>
#include <QTest>

using PaneroDriveFilter::Kind;

class PaneroDrivesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void classify_data()
    {
        QTest::addColumn<QString>("mountPoint");
        QTest::addColumn<QString>("fsType");
        QTest::addColumn<QString>("device");
        QTest::addColumn<bool>("paneroMount");
        QTest::addColumn<int>("expected");
        const int hidden = int(Kind::Hidden), local = int(Kind::Local), network = int(Kind::Network), root = int(Kind::Root);
        // mount table of a Zorin OS 18 desktop
        QTest::newRow("root") << "/" << "ext4" << "/dev/nvme0n1p2" << false << root;
        QTest::newRow("efi") << "/boot/efi" << "vfat" << "/dev/nvme0n1p1" << false << hidden;
        QTest::newRow("snap") << "/snap/firefox/7084" << "squashfs" << "/dev/loop3" << false << hidden;
        QTest::newRow("snap on loop, other type") << "/media/x" << "ext4" << "/dev/loop9" << false << hidden;
        QTest::newRow("appimage") << "/tmp/.mount_BambuSPoCnbk" << "fuse.BambuStudio.AppImage" << "BambuStudio.AppImage" << false << hidden;
        QTest::newRow("portal") << "/run/user/1000/doc" << "fuse.portal" << "portal" << false << hidden;
        QTest::newRow("gvfs") << "/run/user/1000/gvfs" << "fuse.gvfsd-fuse" << "gvfsd-fuse" << false << hidden;
        QTest::newRow("tmpfs") << "/run" << "tmpfs" << "tmpfs" << false << hidden;
        QTest::newRow("panero cloud") << "/run/user/1000/panero-cloud/OneDrive" << "fuse.rclone" << "OneDrive:" << true << hidden;
        QTest::newRow("docker") << "/var/lib/docker/overlay2/x/merged" << "overlay" << "overlay" << false << hidden;
        QTest::newRow("home partition") << "/home" << "ext4" << "/dev/sda1" << false << hidden;
        // inside a container (toolbox, distrobox, Docker): files and caches bind-mounted in
        QTest::newRow("container /etc/hosts") << "/etc/hosts" << "ext4" << "/dev/nvme0n1p2" << false << hidden;
        QTest::newRow("container resolv.conf") << "/etc/resolv.conf" << "ext4" << "/dev/nvme0n1p2" << false << hidden;
        QTest::newRow("container apt cache") << "/var/cache/apt/archives" << "ext4" << "/dev/nvme0n1p2" << false << hidden;
        // user-facing
        QTest::newRow("usb stick") << "/media/norbert/USB-STICK" << "vfat" << "/dev/sdb1" << false << local;
        QTest::newRow("data disk") << "/mnt/data" << "ext4" << "/dev/sdc1" << false << local;
        QTest::newRow("smb") << "/mnt/nas" << "cifs" << "//nas/share" << false << network;
        QTest::newRow("nfs") << "/mnt/backup" << "nfs4" << "nas:/export/backup" << false << network;
        QTest::newRow("sshfs") << "/home/norbert/server" << "fuse.sshfs" << "me@server:/srv" << false << network;
    }
    void classify()
    {
        QFETCH(QString, mountPoint);
        QFETCH(QString, fsType);
        QFETCH(QString, device);
        QFETCH(bool, paneroMount);
        QFETCH(int, expected);
        QCOMPARE(int(PaneroDriveFilter::classify(mountPoint, fsType, device, QStringLiteral("/home/norbert"), paneroMount)), expected);
    }
    void networkLabel()
    {
        QCOMPARE(PaneroDriveFilter::networkLabel(QStringLiteral("/mnt/nas"), QStringLiteral("cifs"), QStringLiteral("//nas/share")),
                 QStringLiteral("share on nas"));
        QCOMPARE(PaneroDriveFilter::networkLabel(QStringLiteral("/mnt/b"), QStringLiteral("nfs4"), QStringLiteral("nas:/export/backup")),
                 QStringLiteral("backup on nas"));
        QCOMPARE(PaneroDriveFilter::networkLabel(QStringLiteral("/mnt/s"), QStringLiteral("fuse.sshfs"), QStringLiteral("me@server:/srv/files")),
                 QStringLiteral("files on server"));
        QCOMPARE(PaneroDriveFilter::networkLabel(QStringLiteral("/mnt/odd"), QStringLiteral("9p"), QStringLiteral("hostshare")),
                 QStringLiteral("odd"));
    }

    void gioPhones()
    {
        // D-047/D-048: gvfs names the phone by udev's model code, before and after it
        // opens it (the phone's own name comes from KDE's MTP service or from memory)
        const QString closed = QStringLiteral(
            "Drive(0): KXG60ZNV512G NVMe KIOXIA 512GB\n"
            "  Type: GProxyDrive (GProxyVolumeMonitorUDisks2)\n"
            "   unix-device: '/dev/nvme0n1'\n"
            "Volume(0): V2515\n"
            "  Type: GProxyVolume (GProxyVolumeMonitorMTP)\n"
            "  ids:\n"
            "   unix-device: '/dev/bus/usb/003/055'\n"
            "  activation_root=mtp://vivo_V2515_10AG44133K0055M/\n"
            "Volume(1): someone@example.com\n"
            "  activation_root=google-drive://someone@example.com/\n"
            "  Mount(0): someone@example.com -> google-drive://someone@example.com/\n");
        auto phones = PaneroDriveFilter::parseGioPhones(closed);
        QCOMPARE(phones.size(), 1);
        QCOMPARE(phones[0].name, QStringLiteral("V2515"));
        QCOMPARE(phones[0].uri, QStringLiteral("mtp://vivo_V2515_10AG44133K0055M/"));
        QCOMPARE(phones[0].device, QStringLiteral("/dev/bus/usb/003/055"));

        // as `gio mount -li` lists a phone gvfs has open (owner's machine, 2026-12-04)
        const QString open = closed
            + QStringLiteral("  Mount(0): V2515 -> mtp://vivo_V2515_10AG44133K0055M/\n"
                             "    Type: GProxyShadowMount (GProxyVolumeMonitorMTP)\n"
                             "Mount(1): mtp -> mtp://vivo_V2515_10AG44133K0055M/\n"
                             "  Type: GDaemonMount\n");
        phones = PaneroDriveFilter::parseGioPhones(open);
        QCOMPARE(phones.size(), 1);
        QCOMPARE(phones[0].name, QStringLiteral("V2515"));
        QVERIFY(PaneroDriveFilter::parseGioPhones(QString()).isEmpty());
    }

    void gvfsPhoneFolder()
    {
        // dev.4 (owner): Files had the phone open, Panero looked for a lowercase folder
        // (QUrl::host()), did not find it and fell back to mtp:/, which cannot open a
        // phone that gvfs holds
        const QString name = PaneroDriveFilter::gvfsFolderName(QStringLiteral("mtp://vivo_V2515_10AG44133K0055M/"));
        QCOMPARE(name, QStringLiteral("mtp:host=vivo_V2515_10AG44133K0055M"));
        QCOMPARE(PaneroDriveFilter::gvfsFolderName(QStringLiteral("afc://00008030-001A/")), QStringLiteral("afc:host=00008030-001A"));
        QVERIFY(PaneroDriveFilter::gvfsFolderName(QStringLiteral("mtp:///")).isEmpty());
        const QStringList entries{QStringLiteral("google-drive:host=example.com,user=someone"),
                                  QStringLiteral("mtp:host=vivo_V2515_10AG44133K0055M")};
        QCOMPARE(PaneroDriveFilter::findGvfsFolder(name, entries), QStringLiteral("mtp:host=vivo_V2515_10AG44133K0055M"));
        QCOMPARE(PaneroDriveFilter::findGvfsFolder(name.toLower(), entries), QStringLiteral("mtp:host=vivo_V2515_10AG44133K0055M"));
        QVERIFY(PaneroDriveFilter::findGvfsFolder(QStringLiteral("mtp:host=other"), entries).isEmpty());
        QVERIFY(PaneroDriveFilter::findGvfsFolder(QString(), entries).isEmpty());
    }

    void addressesOfTheDesktop()
    {
#ifdef Q_OS_WIN
        QSKIP("the addresses of Linux desktops");
#endif
        // D-069: what GNOME and other programs open when Panero is the file manager
        const auto url = [](const char *text) { return PaneroDriveFilter::urlFromDesktop(QString::fromLatin1(text), QStringLiteral("/work"), QStringLiteral("/gvfs")); };
        QCOMPARE(url("trash:///").toString(), QStringLiteral("trash:/"));
        QCOMPARE(url("network:///").toString(), QStringLiteral("smb:/"));
        QCOMPARE(url("computer:///"), QUrl(QStringLiteral("file:///")));
        QCOMPARE(url("recent:///"), QUrl::fromLocalFile(QDir::homePath()));
        QCOMPARE(url("mtp://vivo_V2515_10AG/Internal%20storage/DCIM/"), QUrl::fromLocalFile(QStringLiteral("/gvfs/mtp:host=vivo_V2515_10AG/Internal storage/DCIM")));
        QCOMPARE(url("file:///tmp/a%20b/"), QUrl::fromLocalFile(QStringLiteral("/tmp/a b")));
        QCOMPARE(url("/tmp/x/"), QUrl::fromLocalFile(QStringLiteral("/tmp/x")));
        QCOMPARE(url("sub"), QUrl::fromLocalFile(QStringLiteral("/work/sub")));
        QCOMPARE(url("sftp://user@host/path"), QUrl(QStringLiteral("sftp://user@host/path")));
        QCOMPARE(url("smb://server/share/"), QUrl(QStringLiteral("smb://server/share")));
    }
};

QTEST_GUILESS_MAIN(PaneroDrivesTest)
#include "panerodrivestest.moc"
