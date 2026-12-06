#pragma once

#include <QPixmap>
#include <QWidget>

class QLabel;
class QTextBrowser;
class QTreeWidget;
class GameTableModel;

// Cover art, metadata, files and media of the selected game.
class GameDetailsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit GameDetailsPanel(QWidget* parent = nullptr);

    void showRow(const GameTableModel* model, int sourceRow);
    void clear();

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateImage();
    // Gives the file column the room left by Size and Device, until the user
    // resizes a column themselves.
    void fitFileColumns();

    QLabel* m_image = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_meta = nullptr;
    QTextBrowser* m_description = nullptr;
    QTreeWidget* m_files = nullptr;
    QString m_imagePath;
    QPixmap m_pixmap;
    bool m_userSizedColumns = false;
    bool m_fittingColumns = false;
};
