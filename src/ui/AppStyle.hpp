#pragma once

#include <QProxyStyle>

// The app's style: Fusion, plus a thin line between the columns of every
// multi-column table and tree.
class AppStyle : public QProxyStyle
{
    Q_OBJECT
public:
    AppStyle();

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget = nullptr) const override;
};
