#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

#include <QDialog>

class QLabel;

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget *parent = nullptr);

private slots:
    void copyInfo();

private:
    QString buildPlainText() const;
    QString buildRichText() const;
};

#endif // ABOUTDIALOG_H