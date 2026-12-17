#include "aboutdialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QScreen>
#include <QCoreApplication>
#include <QSysInfo>
#include <QDate>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QDesktopServices>
#include <QUrl>
#include <QDebug>

// ============================================================
// Constantes de contacto y redes
// ============================================================
namespace {

const QString kEmail    = QStringLiteral("yoennisr46@gmail.com");
const QString kHandle   = QStringLiteral("@yoennisr46");
const QString kFacebook = QStringLiteral("https://facebook.com/yoennisr46");
const QString kX        = QStringLiteral("https://x.com/yoennisr46");
const QString kTelegram = QStringLiteral("https://t.me/yoennisr46");

// Crea un botón de red social con el color de la marca.
QPushButton *createSocialButton(QWidget *parent,
                                const QString &label,
                                const QString &brandColor,
                                const QString &url)
{
    auto *btn = new QPushButton(label, parent);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setStyleSheet(QString(
                           "QPushButton {"
                           "  background:%1; color:white; border:none;"
                           "  border-radius: 5px; padding: 6px 14px;"
                           "  font-weight: 600; font-size: 9.5pt;"
                           "}"
                           "QPushButton:hover  { background:%2; }"
                           "QPushButton:pressed { background:%3; }")
                           .arg(brandColor,
                                QColor(brandColor).lighter(115).name(),
                                QColor(brandColor).darker(115).name()));

    QObject::connect(btn, &QPushButton::clicked, parent, [url]() {
        QDesktopServices::openUrl(QUrl(url, QUrl::TolerantMode));
    });
    return btn;
}

} // namespace

// ============================================================
// Constructor
// ============================================================
AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Acerca de PingTool"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setModal(true);

    const int kPrefW = 620;
    const int kPrefH = 620;
    const int kMinW  = 500;
    const int kMinH  = 540;
    resize(kPrefW, kPrefH);
    setMinimumSize(kMinW, kMinH);

    auto *mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(24, 20, 24, 16);
    mainLay->setSpacing(10);

    // ----------------------------------------------------------
    // Encabezado: icono + nombre + versión
    // ----------------------------------------------------------
    auto *headerLay = new QHBoxLayout();
    headerLay->setSpacing(18);

    auto *iconLabel = new QLabel(this);
    iconLabel->setFixedSize(72, 72);
    iconLabel->setAlignment(Qt::AlignCenter);

    QIcon appIcon = QApplication::windowIcon();
    if (appIcon.isNull())
        appIcon = QIcon(QStringLiteral(":/images/network.png"));

    if (!appIcon.isNull()) {
        iconLabel->setPixmap(appIcon.pixmap(72, 72));
    } else {
        iconLabel->setText(QStringLiteral("Ping"));
        iconLabel->setStyleSheet(
            "background:#3498db; color:white; border-radius:8px; "
            "font-weight:700; font-size:20pt;");
    }
    headerLay->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *titleLay = new QVBoxLayout();
    titleLay->setSpacing(2);

    auto *titleLabel = new QLabel(tr("PingTool"), this);
    QFont tf = titleLabel->font();
    tf.setPointSizeF(20);
    tf.setBold(true);
    titleLabel->setFont(tf);
    titleLabel->setStyleSheet("color:#1f2d3d;");

    const QString version = QCoreApplication::applicationVersion().isEmpty()
                                ? QStringLiteral("6.7.12.25")
                                : QCoreApplication::applicationVersion();
    auto *versionLabel = new QLabel(tr("Versión %1").arg(version), this);
    versionLabel->setStyleSheet("color:#7f8c8d; font-size:11pt;");

    auto *taglineLabel = new QLabel(
        tr("Monitor de disponibilidad de red con escaneo,\n"
           "alertas y mapa de dispositivos."), this);
    taglineLabel->setStyleSheet("color:#34495e; font-size:10pt;");

    titleLay->addWidget(titleLabel);
    titleLay->addWidget(versionLabel);
    titleLay->addWidget(taglineLabel);
    titleLay->addStretch(1);

    headerLay->addLayout(titleLay, 1);
    mainLay->addLayout(headerLay);

    auto *sep1 = new QFrame(this);
    sep1->setFrameShape(QFrame::HLine);
    sep1->setFrameShadow(QFrame::Sunken);
    mainLay->addWidget(sep1);

    // ----------------------------------------------------------
    // Autor: avatar (YR) + datos + email + redes sociales
    // [NEW] Sin foto. Se usa un avatar de iniciales.
    // ----------------------------------------------------------
    auto *authorLay = new QHBoxLayout();
    authorLay->setSpacing(18);

    // --- Avatar de iniciales ---
    constexpr int kAvatarSize = 96;
    auto *avatarLabel = new QLabel(this);
    avatarLabel->setFixedSize(kAvatarSize, kAvatarSize);
    avatarLabel->setAlignment(Qt::AlignCenter);
    avatarLabel->setText(QStringLiteral("YR"));
    avatarLabel->setStyleSheet(
        "background:#3498db; color:white;"
        "border: 2px solid #2980b9;"
        "border-radius: 48px;"
        "font-weight: 700; font-size: 26pt;");
    authorLay->addWidget(avatarLabel, 0, Qt::AlignTop);

    // --- Datos del autor ---
    auto *infoLay = new QVBoxLayout();
    infoLay->setSpacing(4);

    auto *authorTitle = new QLabel(tr("Desarrollado por"), this);
    authorTitle->setStyleSheet("color:#7f8c8d; font-size:9.5pt; font-weight:600;");

    auto *authorName = new QLabel(tr("<b>Yoennis Rodriguez Cabrera</b>"), this);
    authorName->setTextFormat(Qt::RichText);
    authorName->setStyleSheet("font-size:12.5pt; color:#2c3e50;");

    auto *authorHandle = new QLabel(
        tr("<span style='color:#7f8c8d; font-size:10pt;'>%1</span>")
            .arg(kHandle), this);
    authorHandle->setTextFormat(Qt::RichText);

    // --- Email destacado y clicable [NEW] ---
    auto *emailLabel = new QLabel(this);
    emailLabel->setTextFormat(Qt::RichText);
    emailLabel->setText(
        QStringLiteral("<a href='mailto:%1' "
                       "style='color:#2980b9; text-decoration:none;'>"
                       "%1</a>")
            .arg(kEmail));
    emailLabel->setCursor(Qt::PointingHandCursor);
    emailLabel->setOpenExternalLinks(true);
    emailLabel->setToolTip(tr("Enviar correo a %1").arg(kEmail));
    emailLabel->setStyleSheet("font-size:10pt;");

    // --- Redes sociales ---
    auto *socialLay = new QHBoxLayout();
    socialLay->setSpacing(8);

    auto *btnFacebook = createSocialButton(
        this, QStringLiteral("Facebook"),
        QStringLiteral("#1877F2"), kFacebook);

    auto *btnX = createSocialButton(
        this, QStringLiteral("X"),
        QStringLiteral("#000000"), kX);

    auto *btnTelegram = createSocialButton(
        this, QStringLiteral("Telegram"),
        QStringLiteral("#0088cc"), kTelegram);

    socialLay->addWidget(btnFacebook);
    socialLay->addWidget(btnX);
    socialLay->addWidget(btnTelegram);
    socialLay->addStretch(1);

    infoLay->addWidget(authorTitle);
    infoLay->addWidget(authorName);
    infoLay->addWidget(authorHandle);
    infoLay->addWidget(emailLabel);
    infoLay->addSpacing(6);
    infoLay->addLayout(socialLay);

    authorLay->addLayout(infoLay, 1);
    mainLay->addLayout(authorLay);

    auto *sep2 = new QFrame(this);
    sep2->setFrameShape(QFrame::HLine);
    sep2->setFrameShadow(QFrame::Sunken);
    mainLay->addWidget(sep2);

    // ----------------------------------------------------------
    // Información técnica
    // ----------------------------------------------------------
    auto *techLabel = new QLabel(buildRichText(), this);
    techLabel->setTextFormat(Qt::RichText);
    techLabel->setWordWrap(true);
    techLabel->setStyleSheet("color:#34495e; font-size:9.5pt;");
    mainLay->addWidget(techLabel);

    mainLay->addStretch(1);

    // ----------------------------------------------------------
    // Footer: copyright + botones
    // ----------------------------------------------------------
    auto *footLay = new QHBoxLayout();
    const int year = QDate::currentDate().year();
    auto *copyright = new QLabel(
        tr("© %1 Yoennis Rodriguez Cabrera — Software libre").arg(year), this);
    copyright->setStyleSheet("color:#95a5a6; font-size:8.5pt;");
    footLay->addWidget(copyright);
    footLay->addStretch(1);

    auto *btnCopy  = new QPushButton(tr("Copiar información"), this);
    auto *btnClose = new QPushButton(tr("Cerrar"), this);
    btnClose->setDefault(true);
    footLay->addWidget(btnCopy);
    footLay->addWidget(btnClose);

    mainLay->addLayout(footLay);

    connect(btnCopy,  &QPushButton::clicked, this, &AboutDialog::copyInfo);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    // ----------------------------------------------------------
    // Centrar en pantalla
    // ----------------------------------------------------------
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect sg = screen->availableGeometry();
        move(sg.center() - frameGeometry().center() + pos());
    }
}

// ============================================================
// Información técnica (rich text)
// ============================================================
QString AboutDialog::buildRichText() const
{
    const QString version = QCoreApplication::applicationVersion().isEmpty()
    ? QStringLiteral("6.7.12.25")
    : QCoreApplication::applicationVersion();
    const QString qtVersion = QString::fromLatin1(QT_VERSION_STR);
    const QString osInfo    = QSysInfo::prettyProductName();
    const QString kernel    = QSysInfo::kernelType() + " "
                           + QSysInfo::kernelVersion();

    return QStringLiteral(
               "<table cellspacing='4' cellpadding='0'>"
               "<tr><td><b>Aplicación:</b></td><td>PingTool v%1</td></tr>"
               "<tr><td><b>Compilado con:</b></td><td>Qt %2</td></tr>"
               "<tr><td><b>Sistema:</b></td><td>%3</td></tr>"
               "<tr><td><b>Kernel:</b></td><td>%4</td></tr>"
               "<tr><td><b>Email:</b></td><td><a href='mailto:%5'>%5</a></td></tr>"
               "<tr><td><b>Licencia:</b></td><td>Software libre de uso interno</td></tr>"
               "</table>")
        .arg(version.toHtmlEscaped(),
             qtVersion.toHtmlEscaped(),
             osInfo.toHtmlEscaped(),
             kernel.toHtmlEscaped(),
             kEmail.toHtmlEscaped());
}

// ============================================================
// Información técnica (texto plano, para copiar al portapapeles)
// ============================================================
QString AboutDialog::buildPlainText() const
{
    const QString version = QCoreApplication::applicationVersion().isEmpty()
    ? QStringLiteral("6.7.12.25")
    : QCoreApplication::applicationVersion();
    const QString qtVersion = QString::fromLatin1(QT_VERSION_STR);
    const QString osInfo    = QSysInfo::prettyProductName();
    const QString kernel    = QSysInfo::kernelType() + " "
                           + QSysInfo::kernelVersion();

    return QStringLiteral(
               "PingTool v%1\n"
               "Monitor de disponibilidad de red con escaneo, alertas y mapa de dispositivos.\n"
               "\n"
               "Desarrollado por: Yoennis Rodriguez Cabrera\n"
               "Email:    %2\n"
               "Contacto: %3\n"
               "  Facebook: %4\n"
               "  X:        %5\n"
               "  Telegram: %6\n"
               "\n"
               "Compilado con: Qt %7\n"
               "Sistema: %8\n"
               "Kernel: %9\n"
               "\n"
               "Licencia: Software libre de uso interno\n")
        .arg(version, kEmail, kHandle, kFacebook, kX, kTelegram,
             qtVersion, osInfo, kernel);
}

void AboutDialog::copyInfo()
{
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(buildPlainText());
}