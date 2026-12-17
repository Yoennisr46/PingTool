#ifndef CENTEREDMESSAGEBOX_H
#define CENTEREDMESSAGEBOX_H

#include <QMessageBox>
#include <QGuiApplication>
#include <QScreen>

class CenteredMessageBox : public QMessageBox {
    Q_OBJECT
public:
    using QMessageBox::QMessageBox;

    static void information(QWidget *parent, const QString &title, const QString &text,
                            StandardButtons buttons = Ok, StandardButton def = NoButton) {
        showBox(Information, parent, title, text, buttons, def);
    }
    static void warning(QWidget *parent, const QString &title, const QString &text,
                        StandardButtons buttons = Ok, StandardButton def = NoButton) {
        showBox(Warning, parent, title, text, buttons, def);
    }
    static void critical(QWidget *parent, const QString &title, const QString &text,
                         StandardButtons buttons = Ok, StandardButton def = NoButton) {
        showBox(Critical, parent, title, text, buttons, def);
    }
    static int question(QWidget *parent, const QString &title, const QString &text,
                        StandardButtons buttons = Yes | No,
                        StandardButton def = No) {
        return showBox(Question, parent, title, text, buttons, def);
    }

    static int showBox(Icon icon, QWidget *parent, const QString &title,
                       const QString &text, StandardButtons buttons,
                       StandardButton def) {
        CenteredMessageBox box(parent);
        box.setIcon(icon);
        box.setWindowTitle(title);
        box.setText(text);
        box.setStandardButtons(buttons);
        if (def != NoButton) box.setDefaultButton(def);

#ifndef Q_OS_WIN
        // En Linux (Wayland/X11) algunos temas cortan textos largos;
        // forzamos un ancho mínimo. En Windows dejamos el tamaño nativo
        // (QMessageBox ya se ajusta solo y queda como los diálogos estándar).
        box.setStyleSheet("QLabel#qt_msgbox_label { min-width: 380px; }");
#endif

        box.adjustSize();
        centerOnParentOrScreen(&box, parent);
        return box.exec();
    }

private:
    static void centerOnParentOrScreen(QWidget *dialog, QWidget *parent) {
        if (parent && parent->isVisible() && parent->windowHandle()) {
            const QRect pg = parent->frameGeometry();
            dialog->move(pg.center() - dialog->frameGeometry().center() + dialog->pos());
        } else if (auto *screen = QGuiApplication::primaryScreen()) {
            const QRect sg = screen->availableGeometry();
            dialog->move(sg.center() - dialog->frameGeometry().center() + dialog->pos());
        }
    }
};

#endif // CENTEREDMESSAGEBOX_H