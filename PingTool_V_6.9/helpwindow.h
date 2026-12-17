#ifndef HELPWINDOW_H
#define HELPWINDOW_H

#include <QDialog>

class QTextBrowser;
class QLineEdit;
class QPushButton;

class HelpWindow : public QDialog {
    Q_OBJECT
public:
    explicit HelpWindow(QWidget *parent = nullptr);

    // Devuelve el HTML completo del manual (útil para reutilizarlo
    // en otro widget o para exportarlo).
    static QString manualHtml();

private slots:
    void onSearchTextChanged(const QString &text);
    void onFindNext();
    void onFindPrevious();
    void onAnchorClicked(const QUrl &url);

private:
    QLineEdit    *m_search  = nullptr;
    QPushButton  *m_prevBtn = nullptr;
    QPushButton  *m_nextBtn = nullptr;
    QTextBrowser *m_browser = nullptr;
};

#endif // HELPWINDOW_H