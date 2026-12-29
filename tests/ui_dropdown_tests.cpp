#include "combo_popup.hpp"
#include <QImage>
#include <QDebug>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QApplication::setStyle("Fusion");
    darkelf::accentBaseStyle()="QWidget{background:#09090c;color:#eeeaf3;font-size:14px;}"
        "QComboBox{background:#19141f;border:1px solid #493657;border-radius:7px;padding:8px 12px;}";
    QWidget host;
    host.resize(500,400);
    auto *combo=new darkelf::ComboBox(&host);
    combo->setGeometry(20,20,220,40);
    combo->addItem("First");
    combo->addItem("Second");
    combo->addItem("Third");
    host.show();
    for(const auto &preset:darkelf::accents) {
        darkelf::applyAccent(app,QString::fromLatin1(preset.id));
        combo->setCurrentIndex(0);
        QImage closed(combo->size(),QImage::Format_ARGB32_Premultiplied);
        closed.fill(Qt::transparent);
        combo->render(&closed,QPoint(),QRegion(),QWidget::DrawChildren);
        const QColor closedFill=closed.pixelColor(4,closed.height()/2);
        if(closedFill.alpha()!=255 || closedFill.rgb()!=darkelf::comboShade("#19141f").rgb() ||
           closed.pixelColor(0,0)==closedFill) {
            qCritical()<<"Rounded closed selector paint failed"<<preset.id;return 6;
        }
        combo->showPopup();
        app.processEvents();
        auto *popup=combo->findChild<QWidget *>("darkelfRoundedPopup");
        if(!popup || !popup->isVisible()) {qCritical()<<"Popup failed to show"<<preset.id;return 1;}
        auto *list=popup->findChild<QListView *>("darkelfComboList");
        if(!list || !list->isVisible() || popup->height()<3*30) {
            qCritical()<<"Popup rows are clipped"<<preset.id;return 2;
        }
        QImage image(popup->size(),QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        popup->render(&image,QPoint(),QRegion(),QWidget::DrawChildren);
        const QColor edge=image.pixelColor(4,image.height()/2);
        if(edge.alpha()!=255 || edge.rgb()!=darkelf::comboShade("#1a1520").rgb()) {
            qCritical()<<"Popup interior is not opaque themed color"<<preset.id<<edge;return 3;
        }
        if(image.pixelColor(0,0).alpha()==255 && image.pixelColor(0,0)==edge) {
            qCritical()<<"Popup appears square"<<preset.id;return 4;
        }
        QKeyEvent choose(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        list->setCurrentIndex(combo->model()->index(1,combo->modelColumn()));
        QCoreApplication::sendEvent(list,&choose);
        if(combo->currentIndex()!=1 || popup->isVisible()) {
            qCritical()<<"Keyboard selection failed"<<preset.id;return 5;
        }
    }
    qInfo()<<"PASS: rounded/opaque popup and keyboard selection, all ten themes";
}
