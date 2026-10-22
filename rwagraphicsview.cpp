#include "rwagraphicsview.h"
#include <QPainter>
#include <algorithm>
#include <cmath>
#include "rwastyles.h"
#include "rwathemedicon.h"
#include <math.h>

// Pads a rendered flag icon (landmark.svg) onto a square transparent canvas so
// that the bottom of the flag pole is at the canvas centre. The tip's place
// inside images/landmark.svg (viewBox 0 -960 960 960) follows from its path:
// the pole spans x 222.46..266.31 (centre 244.4 -> 0.2546 of the width) and
// ends at y -442.85 + 288.43 + 15.9 = -138.52 (-> 0.8557 of the height).
static QPixmap flagMarkerPixmap(const QPixmap &icon)
{
    const qreal tipX = 0.2546 * icon.width();
    const qreal tipY = 0.8557 * icon.height();
    // big enough to hold the icon with the tip at the centre, and even.
    const int half = int(std::ceil(std::max({tipX, icon.width() - tipX, tipY, icon.height() - tipY}))) + 1;
    QPixmap canvas(2 * half, 2 * half);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(QPointF(half - tipX, half - tipY), icon);
    return canvas;
}

RwaGraphicsView::RwaGraphicsView(QWidget *parent, RwaScene *scene, QString name) :
    RwaView(parent, scene, name)
{
    QString path = backend->completeBundlePath;

    // Simulation start and stop rebuild the markers (moving-position markers come and go);
    // every tick in between only moves them.
    connect(backend, SIGNAL(sendRedrawAssets()),
            this, SLOT(redrawAssets()));
    connect(backend, SIGNAL(sendAssetPositionsChanged()),
            this, SLOT(updateAssetPositions()));

    stateLineEditVisible = false;
    entityLineEditVisible = false;
    assetLineEditVisible = false;
    entityVisible = false;
    assetsVisible = false;
    onlyAssetsOfCurrentStateVisible = false;
    statesVisible = false;
    stateRadiusVisible = false;
    assetStartPointsVisible = true;
    assetMovingPointVisible = true;
    assetReflectionsVisible = true;
    sceneRadiusVisible = false;

    rightLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    leftLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    innerLayout = new QBoxLayout(QBoxLayout::LeftToRight);

    zoomInButton = new QPushButton("+", this);
    zoomOutButton = new QPushButton("-", this);
    zoomInButton->setMinimumWidth(50);
    zoomInButton->setFixedHeight(20);
    zoomOutButton->setFixedWidth(50);
    zoomOutButton->setFixedHeight(20);
    zoomInButton->setStyleSheet(rwaButtonStyleSheet);
    zoomOutButton->setStyleSheet(rwaButtonStyleSheet);

    mc = new MapControl(QSize(250,250), MapControl::MouseMode::Panning, this);
    updateTileCache(); // before the first tile request: the map widget's default cache dir is the working directory
    mapadapter = new OSMMapAdapter();
    l = new MapLayer("Custom Layer", mapadapter);
    mc->addLayer(l);

    scenesLayer = new GeometryLayer("Scene Layer", mapadapter);
    scenesLayer->setActivePixmap(QPixmap(path+"images/sceneselected.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    scenesLayer->setPassivePixmap(QPixmap(path+"images/scene.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    mc->addLayer(scenesLayer);

    sceneRadiusLayer = new GeometryLayer("Scene Area Layer", mapadapter);
    mc->addLayer(sceneRadiusLayer);

    statesLayer = new GeometryLayer("Geometry Layer", mapadapter);
    statesLayer->setActivePixmap(QPixmap(path+"images/stateselected.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    statesLayer->setPassivePixmap(QPixmap(path+"images/state.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    mc->addLayer(statesLayer);

    stateRadiusLayer = new GeometryLayer("Radius Layer", mapadapter);
    mc->addLayer(stateRadiusLayer);

    assetTrajectoryLayer = new GeometryLayer("Asset Trajectory Layer", mapadapter);
    mc->addLayer(assetTrajectoryLayer);

    assetLayer = new GeometryLayer("Asset Layer", mapadapter);
    assetLayer->setActivePixmap(QPixmap(path+"images/audiosourceselected.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    assetLayer->setPassivePixmap(QPixmap(path+"images/audiosource.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    assetLayer->setPixmap3(QPixmap(path+"images/audiochannelsource.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    assetLayer->setPixmap4(QPixmap(path+"images/movingAssetAnchor.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    assetLayer->setPixmap5(QPixmap(path+"images/movingAssetStart.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    mc->addLayer(assetLayer);

    // channel/start point/moving position icons of the selected asset get the
    // selection color of audiosourceselected.svg, so everything belonging to
    // the selected asset reads as one group
    QColor selectionColor("#F19E39");
    QByteArray assetIconBlue("#2854C5");
    selectedChannelPixmap = rwaRenderRecoloredSvg(path+"images/audiochannelsource.svg", selectionColor, QSize(21, 21), 1.0, assetIconBlue);
    selectedAnchorPixmap = rwaRenderRecoloredSvg(path+"images/movingAssetAnchor.svg", selectionColor, QSize(21, 21), 1.0, assetIconBlue);
    selectedStartPointPixmap = rwaRenderRecoloredSvg(path+"images/movingAssetStart.svg", selectionColor, QSize(21, 21), 1.0, assetIconBlue);
    trajectoryPen = QPen(QColor(QString::fromLatin1(assetIconBlue)), 1.5, Qt::DotLine, Qt::RoundCap);
    selectedTrajectoryPen = QPen(selectionColor, 1.5, Qt::DotLine, Qt::RoundCap);

    assetReflectionLayer = new GeometryLayer("Asset Reflection Layer", mapadapter);
    assetReflectionLayer->setActivePixmap(QPixmap(path+"images/audioreflectionactive.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    assetReflectionLayer->setPassivePixmap(QPixmap(path+"images/audioreflectionpassive.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    mc->addLayer(assetReflectionLayer);

    // Landmarks (flags) sit below the hero so the hero stays draggable on top.
    // The map centres every pixmap on its coordinate, so the flag icon is
    // padded onto a canvas whose centre is the tip of the flag pole: the tip,
    // not the icon's middle, marks the recorded position.
    landmarkLayer = new GeometryLayer("Landmark Layer", mapadapter);
    landmarkPassivePixmap = flagMarkerPixmap(QPixmap(path+"images/landmark.svg").scaled(21, 21, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    landmarkActivePixmap = flagMarkerPixmap(rwaRenderRecoloredSvg(path+"images/landmark.svg", selectionColor, QSize(21, 21), 1.0, assetIconBlue));
    landmarkLayer->setActivePixmap(landmarkActivePixmap);
    landmarkLayer->setPassivePixmap(landmarkPassivePixmap);
    mc->addLayer(landmarkLayer);

    entityLayer = new GeometryLayer("Client Layer", mapadapter);
    entityLayer->setActivePixmap(QPixmap(path+"images/hero4.png"));
    mc->addLayer(entityLayer);

    mc->setParent(this);
    mc->showScale(true);
    mc->setView(QPointF(8.26,50));
    mc->setZoom(18);
    mapCoordinates = (QPointF(8.26,50));
    connect(backend, SIGNAL(newGameLoaded()), this, SLOT(initNewGame()));
    connect(backend, SIGNAL(projectPathsChanged()), this, SLOT(updateTileCache()));
}

void RwaGraphicsView::setMap2AreaZoomLevel(RwaArea *area)
{
    mc->setZoom(area->getZoom());
}

void RwaGraphicsView::setCurrentScene(RwaScene *scene)
{
    if(!scene)
         return;

    RwaView::setCurrentScene(scene);

    if(stateRadiusVisible)
       redrawStateRadii();
    if(statesVisible)
       redrawStates();
    if(sceneRadiusVisible)
        redrawSceneRadii();
    if(scenesVisible)
        redrawScenes();
    if(sceneRadiusVisible)
        redrawSceneRadii();
}

void RwaGraphicsView::setCurrentState(RwaState *state)
{
    if(!state)
         return;

    RwaView::setCurrentState(state);

    if(statesVisible)
        updateStatePixmaps();

    if(assetsVisible)
        redrawAssets();

    if(stateRadiusVisible && onlyRadiiOfCurrentStateVisible)
        redrawRadiusOfCurrentState();

    if(stateRadiusVisible && !onlyRadiiOfCurrentStateVisible)
        redrawStateRadii();


}

void RwaGraphicsView::setCurrentAsset(RwaAsset1 *asset)
{
    if(!asset)
        return;

    RwaView::setCurrentAsset(asset);

   // redrawAssets();

    updateAssetPixmaps();
    updateReflectionPixmaps();
}

void RwaGraphicsView::updateTileCache()
{
    mc->enablePersistentCache(QDir(backend->tileCachePath()));
}

void RwaGraphicsView::initNewGame()
{
    updateTileCache();
    currentEntityPoint = nullptr;
    entityLayer->clearGeometries();
    entityInitialized = false;
}

void RwaGraphicsView::addZoomButtons()
{
    innerLayout->setAlignment(Qt::AlignTop);
    mc->setLayout(innerLayout);
    leftLayout->addWidget(zoomInButton);
    leftLayout->addWidget(zoomOutButton);
    rightLayout->setAlignment(Qt::AlignRight);
    leftLayout->setAlignment(Qt::AlignLeft);
    innerLayout->addLayout(leftLayout);
    innerLayout->addLayout(rightLayout);
    connect(zoomInButton, SIGNAL(clicked(bool)), this, SLOT(zoomIn()));
    connect(zoomOutButton, SIGNAL(clicked(bool)), this, SLOT(zoomOut()));
}

double RwaGraphicsView::getDistanceInPxFromGps(QPointF p1, QPointF p2)
{
    QPointF point1;
    QPointF endCoordinate;
    point1 = mapadapter->coordinateToDisplay(p1);
    endCoordinate = mapadapter->coordinateToDisplay(p2);
    return sqrt(pow(point1.x()-endCoordinate.x(),2) + pow(point1.y()-endCoordinate.y(),2)) * 2; // corrected from diameter to radius with factor 2
}

double RwaGraphicsView::getDistanceInPxFromScreen(QPointF p1, QPointF p2)
{
    return sqrt(pow(p1.x()-p1.x(),2) + pow(p1.y()-p2.y(),2));
}

void RwaGraphicsView::setTool(qint32 tool)
{
    this->tool = tool;
    switch(tool)
    {
        case(RWATOOL_ARROW):
        {
            setCursor(Qt::ArrowCursor);
            break;
        }
        case(RWATOOL_PEN):
        {
            setCursor(Qt::CrossCursor);
            break;
        }
        case(RWATOOL_RUBBER):
        {
            setCursor(Qt::OpenHandCursor);
            break;
        }
//        case(RWATOOL_MARKEE):
//        {
//            setCursor(Qt::IBeamCursor);
//            break;
//        }
        default:break;
    }
}

void RwaGraphicsView::setEntitiesVisible(bool entitiesVisible)
{
    this->entityVisible = entitiesVisible;
}

void RwaGraphicsView::setStatesVisible(bool statesVisible)
{
    this->statesVisible = statesVisible;
}

void RwaGraphicsView::setStateRadiusVisible(bool radiusVisible)
{
    stateRadiusVisible = radiusVisible;
    if(stateRadiusVisible)
        redrawStateRadii();
    else
        stateRadiusLayer->clearGeometries();
}

void RwaGraphicsView::setAssetsVisible(bool onOff)
{
    this->assetsVisible = onOff;
    assetLayer->setVisible(onOff);
    assetTrajectoryLayer->setVisible(onOff);
    redrawAssets();
}

void RwaGraphicsView::setRadiiVisible(bool onOff)
{
    this->stateRadiusVisible = onOff;
    stateRadiusLayer->setVisible(onOff);
    redrawStateRadii();
}

void RwaGraphicsView::setLandmarksVisible(bool onOff)
{
    landmarksVisible = onOff;
    landmarkLayer->setVisible(onOff);
    redrawLandmarks();
}

// flag plus name label. Like drawState, a (hidden) line edit is attached too:
// the point only draws its label when it also owns a line edit.
void RwaGraphicsView::drawLandmark(RwaLandmark *landmark, bool isActive)
{
    if(!landmark)
        return;

    QmapPoint *point = new QmapPoint(landmark->getCoordinates()[0], landmark->getCoordinates()[1],
                                     isActive ? landmarkLayer->getActivePixmap() : landmarkLayer->getPassivePixmap(),
                                     landmark);
    QLineEdit *nameEdit = new QLineEdit(mc);
    nameEdit->setFixedWidth(80);
    nameEdit->setFixedHeight(21);
    QLabel *nameLabel = new QLabel(mc);
    nameLabel->setFixedWidth(100);
    nameLabel->setFixedHeight(21);
    point->addLineEditWidget(nameEdit);
    point->addLabelWidget(nameLabel);
    point->setLineEditVisible(false);
    point->setLabelVisible(true);
    // the canvas centre is the pole tip (flagMarkerPixmap): label a little
    // right of the pole and below the flag.
    const QPixmap *pixmap = point->pixmap();
    point->setLabelOffset(QPoint(pixmap->width() / 2 + 4, pixmap->height() / 2 + 3));
    landmarkLayer->addGeometry(point);
}

void RwaGraphicsView::redrawLandmarks()
{
    currentLandmarkPoint = nullptr;
    landmarkLayer->clearGeometries();

    if(currentLandmark && !backend->getLandmarks().contains(currentLandmark))
        currentLandmark = nullptr;   // deleted or replaced by a reload

    if(landmarksVisible)
    {
        foreach(RwaLandmark *landmark, backend->getLandmarks())
            drawLandmark(landmark, landmark == currentLandmark);
    }

    // clearing a layer removes the label widgets at once but leaves the
    // pixmaps on screen until the next paint, so ask for one (a delete via
    // the Delete key or the context menu has no mouse event to trigger it).
    mc->updateRequestNew();
}

void RwaGraphicsView::movePixmapsOfCurrentAsset(double dx, double dy)
{
    for (int j=0; j<assetLayer->geometries.count(); j++)
    {
        RwaMapItem *point1;
        point1 = static_cast<RwaMapItem *>(assetLayer->geometries.at(j));
        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
        if( (item == currentAsset) && (point1->getRwaType() != RWAPOSITIONTYPE_ASSETSTARTPOINT) )
            point1->move(dx, dy);
    }

    moveReflectionPixmapsOfCurrentAsset(dx, dy);
    updateTrajectories();
}

void RwaGraphicsView::movePixmapsOfCurrentAssetChannel(double dx, double dy, int channel)
{
    for (int j=0; j<assetLayer->geometries.count(); j++)
    {
        RwaMapItem *point1;
        point1 = static_cast<RwaMapItem *>(assetLayer->geometries.at(j));
        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
        if( (item == currentAsset) && (point1->getRwaType() == RWAPOSITIONTYPE_ASSETCHANNEL) && point1->getChannel() == channel)
            point1->move(dx, dy);
    }
}

void RwaGraphicsView::moveReflectionPixmapsOfCurrentAsset(double dx, double dy)
{
    for (int j=0; j<assetReflectionLayer->geometries.count(); j++)
    {
        RwaMapItem *point1;
        point1 = static_cast<RwaMapItem *>(assetReflectionLayer->geometries.at(j));
        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
        if( (item == currentAsset) && (point1->getRwaType() == RWAPOSITIONTYPE_REFLECTIONPOSITION) )
            point1->move(dx, dy);
    }
}

void RwaGraphicsView::movePixmapsOfCurrentAssetReflection(double dx, double dy, int channel)
{
    for (int j=0; j<assetReflectionLayer->geometries.count(); j++)
    {
        RwaMapItem *point1;
        point1 = static_cast<RwaMapItem *>(assetReflectionLayer->geometries.at(j));
        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
        if( (item == currentAsset) && (point1->getRwaType() == RWAPOSITIONTYPE_REFLECTIONPOSITION) && point1->getChannel() == channel)
            point1->move(dx, dy);
    }
}

void RwaGraphicsView::movePixmapsOfAssetReflections(double dx, double dy)
{
    for (int j=0; j<assetReflectionLayer->geometries.count(); j++)
    {
        RwaMapItem *point1;
        point1 = static_cast<RwaMapItem *>(assetReflectionLayer->geometries.at(j));
        if( point1->getRwaType() == RWAPOSITIONTYPE_REFLECTIONPOSITION)
            point1->move(dx, dy);
    }
}

void RwaGraphicsView::movePixmapsOfCurrentScene(double dx, double dy)
{
    QmapPoint *point1;
    //if(statesVisible)
    {
        for (int j=0; j<statesLayer->geometries.count(); j++)
        {
            point1 = static_cast<QmapPoint *>(statesLayer->geometries.at(j));
            RwaState *state = static_cast<RwaState *>(point1->data);
            if(state->getScene() == currentScene)
            {
                point1->move(dx, dy);
                if(assetsVisible)
                {
                    for (int j=0; j<assetLayer->geometries.count(); j++)
                    {
                        point1 = static_cast<QmapPoint *>(assetLayer->geometries.at(j));
                        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
                        if(item->myState == state)
                            point1->move(dx, dy);
                    }
                }

                if(assetReflectionsVisible)
                {
                    for (int j=0; j<assetReflectionLayer->geometries.count(); j++)
                    {
                        point1 = static_cast<QmapPoint *>(assetReflectionLayer->geometries.at(j));
                        RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
                        if(item->myState == state)
                            point1->move(dx, dy);
                    }
                }
            }
        }
    }

    if(stateRadiusVisible)
    {
        for (int j=0; j<stateRadiusLayer->geometries.count(); j++)
        {
            point1 = static_cast<QmapPoint *>(stateRadiusLayer->geometries.at(j));
            RwaState *state = static_cast<RwaState *>(point1->data);
            if(state->getScene() == currentScene)
                point1->move(dx, dy);
        }
    }
}

void RwaGraphicsView::movePixmapsOfCurrentState(double dx, double dy)
{
    QmapPoint *point1;

    if(statesVisible)
    {
        for (int j=0; j<statesLayer->geometries.count(); j++)
        {
            point1 = static_cast<QmapPoint *>(statesLayer->geometries.at(j));
            RwaState *state = static_cast<RwaState *>(point1->data);
            if(state == currentState )
                point1->move(dx, dy);
        }
    }

    if(stateRadiusVisible)
    {
        for (int j=0; j<stateRadiusLayer->geometries.count(); j++)
        {
            point1 = static_cast<QmapPoint *>(stateRadiusLayer->geometries.at(j));
            RwaState *state = static_cast<RwaState *>(point1->data);
            if(state == currentState )
                point1->move(dx, dy);
        }
    }

    if(assetsVisible)
    {
        if(currentState->childrenDoFollowMe())
        {
            for (int j=0; j<assetLayer->geometries.count(); j++)
            {
                point1 = static_cast<QmapPoint *>(assetLayer->geometries.at(j));
                RwaAsset1 *item = static_cast<RwaAsset1 *>(point1->data);
                if(item->myState == currentState )
                    point1->move(dx, dy);
            }

            if(assetReflectionsVisible)
                movePixmapsOfAssetReflections(dx, dy);
        }
    }
    updateTrajectories();
}

void RwaGraphicsView::updateAssetPixmaps()
{
    for (int i=0; i<assetLayer->geometries.count(); i++)
    {
        RwaMapItem *point;
        point = static_cast<RwaMapItem *>(assetLayer->geometries.at(i));
        RwaAsset1 *asset = static_cast<RwaAsset1 *>(point->data);
        if(!asset)
            continue;
        point->setPixmap(assetMarkerPixmap(asset, point->getRwaType(), asset == currentAsset));
    }

    for(Geometry *geometry : assetTrajectoryLayer->geometries)
    {
        RwaTrajectory *trajectory = static_cast<RwaTrajectory *>(geometry);
        trajectory->setTrajectoryPen(trajectory->getRwaItem() == currentAsset ? selectedTrajectoryPen : trajectoryPen);
    }

    if(assetLayer->isVisible())
        assetLayer->setVisible(true);
}

void RwaGraphicsView::updateReflectionPixmaps()
{
    for (int i=0; i<assetReflectionLayer->geometries.count(); i++)
    {
        RwaMapItem *point;
        point = static_cast<RwaMapItem *>(assetReflectionLayer->geometries.at(i));
        RwaAsset1 *asset = static_cast<RwaAsset1 *>(point->data);

        if(currentAsset == asset)
        {
            if(point->getRwaType() == RWAPOSITIONTYPE_REFLECTIONPOSITION)
            {
                if(point->getChannel() == currentAsset->currentReflection)
                    point->setPixmap(assetReflectionLayer->getActivePixmap());
                else
                    point->setPixmap(assetReflectionLayer->getPassivePixmap());
            }
            point->setVisible(true);
        }
        else
            point->setVisible(false);
    }

    assetReflectionLayer->updateRequest();
}

void RwaGraphicsView::updateStatePixmaps()
{
    for (int i=0; i<statesLayer->geometries.count(); i++)
    {
        QmapPoint *point;
        QLineEdit *lineEdit;
        point = static_cast<QmapPoint *>(statesLayer->geometries.at(i));
        if(point->data == currentState)
        {
            point->setPixmap(statesLayer->getActivePixmap());
            lineEdit = point->lineEdit();
            if(!backend->isSimulationRunning() && stateLineEditVisible)
            {
                point->setLineEditVisible(true);
                point->setLabelVisible(false);
            }
        }
        else
        {
            point->setPixmap(statesLayer->getPassivePixmap());
            lineEdit = point->lineEdit();
            point->setLineEditVisible(false);
            point->setLabelVisible(true);
        }
    }
    statesLayer->updateRequest();
}

void RwaGraphicsView::updatePixmaps(RwaLocation1 *active, GeometryLayer *layer)
{
    for (int i=0; i<layer->geometries.count(); i++)
    {
        QmapPoint *point;
        QLineEdit *lineEdit;
        point = static_cast<QmapPoint *>(layer->geometries.at(i));
        if(point->data == active)
        {
            point->setPixmap(layer->getActivePixmap());
            lineEdit = point->lineEdit();
            if(!backend->isSimulationRunning() && stateLineEditVisible)
            {
                point->setLineEditVisible(true);
                point->setLabelVisible(false);
            }
        }
        else
        {
            point->setPixmap(layer->getPassivePixmap());
            lineEdit = point->lineEdit();
            point->setLineEditVisible(false);
            point->setLabelVisible(true);

        }
        //layer->setVisible(true);
    }
}

void RwaGraphicsView::updatePixmaps(QmapPoint *active, GeometryLayer *layer)
{
    for (int i=0; i<layer->geometries.count(); i++)
    {
        QmapPoint *point;
        QLineEdit *lineEdit;
        point = static_cast<QmapPoint *>(layer->geometries.at(i));
        if(point == active)
        {
            point->setPixmap(layer->getActivePixmap());
            lineEdit = point->lineEdit();
            if(!backend->isSimulationRunning() && stateLineEditVisible)
            {
                point->setLineEditVisible(true);
                point->setLabelVisible(false);
            }
        }
        else
        {
            point->setPixmap(layer->getPassivePixmap());
            lineEdit = point->lineEdit();
            point->setLineEditVisible(false);
            point->setLabelVisible(true);
        }
    }
}

void RwaGraphicsView::resizeArea(QPointF myPoint, RwaArea *currentArea)
{
    std::vector<double> myPoint1(2, 0.0);
    myPoint1[0] = myPoint.x();
    myPoint1[1] = myPoint.y();
    int32_t newRadius = static_cast<int32_t>(std::lround(RwaUtilities::calculateDistanceInMeters(currentArea->getCoordinates(), myPoint1)));
    std::vector<double> tmp = currentArea->getCoordinates();
    tmp[1] = (myPoint.y());
    int32_t newWidth = static_cast<int32_t>(std::lround(RwaUtilities::calculateDistanceInMeters(tmp, myPoint1)));
    tmp = currentArea->getCoordinates();
    tmp[0] = (myPoint.x());
    int32_t newHeight = static_cast<int32_t>(std::lround(RwaUtilities::calculateDistanceInMeters(tmp, myPoint1)));

    if(editAreaRadius)
        currentArea->setRadius(newRadius);

    if( (editAreaWidth) && (currentArea->getAreaType() == RWAAREATYPE_SQUARE) )
    {
        currentArea->setWidth(newWidth*2);
        currentArea->setHeight(newWidth*2);
    }

    if( (editAreaHeight) && (currentArea->getAreaType() == RWAAREATYPE_SQUARE) )
    {
        currentArea->setWidth(newHeight*2);
        currentArea->setHeight(newHeight*2);
    }

    if( editAreaWidth && (currentArea->getAreaType() == RWAAREATYPE_RECTANGLE) )
        currentArea->setWidth(newWidth*2);

    if( editAreaHeight && (currentArea->getAreaType() == RWAAREATYPE_RECTANGLE) )
        currentArea->setHeight(newHeight*2);

    if( editAreaCorner && (currentArea->getAreaType() == RWAAREATYPE_POLYGON) )
    {
        std::vector<double> tmp(2, 0.0);
        tmp[0] = myPoint.x();
        tmp[1] = myPoint.y();
        currentArea->corners[areaCornerIndex2Edit] = tmp;
    }
}

bool RwaGraphicsView::mouseDownArea(QPointF myPoint, RwaArea *currentArea)
{
     if(!currentArea) // no scene/state selected yet, or the selection was deleted
         return false;

     double clickDistance;
     double radiusInPx;
     double bearing;
     QPointF somePoint;
     QPointF east, west, north, south;
     QPointF tmp(currentArea->getCoordinates()[0], currentArea->getCoordinates()[1]);

     clickDistance = getDistanceInPxFromGps(tmp, myPoint);
     bearing = RwaUtilities::calculateBearing(tmp, myPoint);

     north = RwaUtilities::calculateDestination(tmp, currentArea->getHeight()/2, 0);
     west = RwaUtilities::calculateDestination(tmp, currentArea->getWidth()/2, 90);
     south = RwaUtilities::calculateDestination(tmp, currentArea->getHeight()/2, 180);
     east = RwaUtilities::calculateDestination(tmp, currentArea->getWidth()/2, 270);

     north = mapadapter->coordinateToDisplay(north);
     east = mapadapter->coordinateToDisplay(east);
     south = mapadapter->coordinateToDisplay(south);
     west = mapadapter->coordinateToDisplay(west);
     somePoint = mapadapter->coordinateToDisplay(myPoint);

     if(currentArea->getAreaType() == RWAAREATYPE_CIRCLE)
     {
         radiusInPx = getDistanceInPxFromGps(tmp,
                     RwaUtilities::calculatePointOnCircle(tmp, currentArea->getRadius()));// * 0.5;

         if(fabs(clickDistance-radiusInPx) < 10)
         {
             mc->setMouseMode(MapControl::None);
             editAreaRadius = true;
             editArea = true;

             if(currentArea->getLocationType() == RWALOCATIONTYPE_SCENE)
                 editSceneArea = true;
             else
                 editStateArea = true;
             return true;
         }
     }

     if(currentArea->getAreaType() == RWAAREATYPE_SQUARE || currentArea->getAreaType() == RWAAREATYPE_RECTANGLE)
     {
         if( (fabs(somePoint.x() - east.x()) < 10)
                 && ( (somePoint.y() > north.y() && somePoint.y() < south.y() ) ) )
             editAreaWidth = true;

         if( (fabs(somePoint.x() - west.x()) < 10)
                 && ( (somePoint.y() > north.y() && somePoint.y() < south.y() ) ) )
             editAreaWidth = true;

         if( (fabs(somePoint.y() - north.y()) < 10)
                 && ( (somePoint.x() > west.x() && somePoint.x() < east.x() ) ) )
             editAreaHeight = true;

         if( (fabs(somePoint.y() - south.y()) < 10)
                 && ( (somePoint.x() > west.x() && somePoint.x() < east.x() ) ) )
             editAreaHeight = true;

         if(editAreaWidth || editAreaHeight)
         {
             mc->setMouseMode(MapControl::None);
             editArea = true;
             if(currentArea->getLocationType() == RWALOCATIONTYPE_SCENE)
                 editSceneArea = true;
             else
                 editStateArea = true;
             return true;
         }
     }

     if(currentArea->getAreaType() == RWAAREATYPE_POLYGON)
     {
         QPoint corner = QPoint();

         for(u_int64_t i = 0; i < currentArea->corners.size(); i++)
         {
             corner = mapadapter->coordinateToDisplay(QPointF(currentArea->corners[i][0], currentArea->corners[i][1]));
             if( (fabs(somePoint.x() - corner.x()) < 6)
                     && (fabs(somePoint.y() - corner.y()) < 6) )
             {
                 editAreaCorner = true;
                 editArea = true;
                 mc->setMouseMode(MapControl::None);
                 areaCornerIndex2Edit = i;

                 if(currentArea->getLocationType() == RWALOCATIONTYPE_SCENE)
                     editSceneArea = true;
                 else
                     editStateArea = true;

                 return true;
             }
         }
     }
     return false;
}

bool RwaGraphicsView::mouseDoubleClickArea(QPointF myPoint, RwaArea *currentArea)
{
    if(!currentArea)
        return false;

    if(currentArea->getAreaType() == RWAAREATYPE_POLYGON)
    {
        std::vector<double> corner(2, 0.0);
        std::vector<double> tmp(2, 0.0);
        tmp[0] = myPoint.x();
        tmp[1] = myPoint.y();

        for(u_int32_t i = 0; i < currentArea->corners.size(); i++)
        {
            corner = currentArea->corners[i];
            if( (fabs(myPoint.x() - corner[0]) < 0.0001)
                    && (fabs(myPoint.y() - corner[1]) < 0.0001) )
            {
                currentArea->corners.erase(currentArea->corners.begin()+i);
                return true;
            }
        }

        u_int64_t lastCornerIndex = currentArea->corners.size() - 1;
        std::vector<double> *lastCorner = &currentArea->corners[lastCornerIndex];
        for(u_int32_t i = 0; i < currentArea->corners.size(); i++)
        {
            if(RwaUtilities::mouseDownOnPolygonVertex1(*lastCorner, currentArea->corners[i], myPoint))
            {
                mc->setMouseMode(MapControl::None);
                currentArea->corners.insert(currentArea->corners.begin()+i, tmp);
                return true;
            }
            lastCorner = &currentArea->corners[i];
        }

        if(currentArea->getLocationType() == RWALOCATIONTYPE_SCENE)
            editSceneArea = true;
        else
            editStateArea = true;
    }
    return false;
}

void RwaGraphicsView::receiveStateName(QString name)
{
    tmpObjectName = name;
    tmpState = currentState; // ugly workaround..
}

void RwaGraphicsView::updateCurrentState()
{
    if(tmpState == currentState) // ugly workaround for editing name in graphicsview followed by mouse down in state list
    {
        if(currentState->objectName() != tmpObjectName.toStdString())
        {
            currentState->setObjectName(tmpObjectName.toStdString());
            emit sendWriteUndo("Renamed State");
        }
    }

    updatePixmaps(currentStatePoint, statesLayer);
    if(stateRadiusVisible)
        drawArea(currentState, stateRadiusLayer);

    if(!(QObject::sender() == this->backend))
        emit sendCurrentScene(currentScene );
}

void RwaGraphicsView::workAroundLineEditBug()
{
    QTimer::singleShot(100, this, SLOT(updateCurrentState()));
}

void RwaGraphicsView::drawArea(RwaArea *area, GeometryLayer *layer, bool isActive)
{
    float radius;
    float width;
    float height;
    QPointF tmp(area->getCoordinates()[0], area->getCoordinates()[1]);

    if(area->getAreaType() == RWAAREATYPE_CIRCLE)
    {
        radius = getDistanceInPxFromGps(tmp,
                    RwaUtilities::calculatePointOnCircle(tmp, area->getRadius()));

        CirclePoint* stateArea = new CirclePoint(area->getCoordinates()[0], area->getCoordinates()[1], radius);
        stateArea->setData(area);
        layer->addGeometry(stateArea);
    }

    if(area->getAreaType() == RWAAREATYPE_RECTANGLE || area->getAreaType() == RWAAREATYPE_SQUARE)
    {
        width = getDistanceInPxFromGps(tmp,
                    RwaUtilities::calculatePointOnCircle(tmp, area->getWidth()/2));

        height = getDistanceInPxFromGps(tmp,
                    RwaUtilities::calculatePointOnCircle(tmp, area->getHeight()/2));

        QPointF northWest = RwaUtilities::calculateNorthWest(tmp, area->getWidth(), area->getHeight());
        QPointF southEast = RwaUtilities::calculateSouthEast(tmp, area->getWidth(), area->getHeight());

        //RectPoint *stateArea = new RectPoint(area->getCoordinates().x(), area->getCoordinates().y(), width, height);
        RectPoint *stateArea = new RectPoint(area->getCoordinates()[0], area->getCoordinates()[1], northWest, southEast);
        if(!isActive)
            stateArea->setPenColor(QColor(240,60,50,200));

        stateArea->setData( area);
        layer->addGeometry(stateArea);
    }

    if(area->getAreaType() == RWAAREATYPE_POLYGON)
    {
        if(!area->corners.empty())
        {
            PolygonPoint *stateArea = new PolygonPoint(area->getCoordinates()[0], area->getCoordinates()[1], &area->corners);
            if(!isActive)
                stateArea->setPenColor(QColor(240,60,50,200));
            stateArea->setData(area);
            layer->addGeometry(stateArea);
        }
    }
}

void RwaGraphicsView::drawScene(RwaScene *scene, bool isActive)
{
    if(!scene)
        return;

    QmapPoint* newPlace;

    if(isActive)
        newPlace = new QmapPoint(scene->getCoordinates()[0], scene->getCoordinates()[1], scenesLayer->getActivePixmap(), scene);
    else
        newPlace = new QmapPoint(scene->getCoordinates()[0], scene->getCoordinates()[1], scenesLayer->getPassivePixmap(), scene);

    scenesLayer->addGeometry(newPlace);
}

void RwaGraphicsView::drawState(RwaState *state, bool isActive)
{
    if(!state)
        return;

    QmapPoint* newPlace;

    if(isActive)
        newPlace = new QmapPoint(state->getCoordinates()[0], state->getCoordinates()[1], statesLayer->getActivePixmap(), state);
    else
        newPlace = new QmapPoint(state->getCoordinates()[0], state->getCoordinates()[1], statesLayer->getPassivePixmap(), state);

    QLineEdit *stateName = new QLineEdit(mc);
    QLabel *stateNameLabel = new QLabel(mc);

    stateName->setText(QString::fromStdString(state->objectName()));
    stateName->setFixedWidth(80);
    stateName->setFixedHeight(21);
    stateNameLabel->setText(QString::fromStdString(state->objectName()));
    stateNameLabel->setFixedWidth(80);
    stateNameLabel->setFixedHeight(21);

    newPlace->addLineEditWidget(stateName);
    newPlace->addLabelWidget(stateNameLabel);

    connect(stateName, SIGNAL(textEdited(QString)), this, SLOT(receiveStateName(QString)));
    connect(stateName, SIGNAL(editingFinished()), this, SLOT(workAroundLineEditBug()));

    if(isActive && stateLineEditVisible && !backend->isSimulationRunning())
         newPlace->setLineEditVisible(true);
    else if(isActive && stateLineEditVisible && backend->isSimulationRunning())
    {
        stateNameLabel->setStyleSheet(rwaSimulationOnLabelActive);
        newPlace->setLabelVisible(true);
    }

    else if(!isActive && stateLineEditVisible && backend->isSimulationRunning())
    {
        stateNameLabel->setStyleSheet(rwaSimulationOnLabelNotActive);
        newPlace->setLabelVisible(true);
    }
    else
        newPlace->setLabelVisible(true);

    statesLayer->addGeometry(newPlace);
}

void RwaGraphicsView::drawAsset(RwaAsset1 *item, bool isActive)
{
    if(!item)
        return;

    RwaMapItem *mapItem;

    if(item->getMute())
        return;

    // The asset's own marker, the one to drag: a speaker where the asset sounds. A moving
    // or rotating asset gets the star instead (the target of the movement, the centre of
    // rotation), its sound is elsewhere: on the travelling speaker below, or on the
    // channel speakers rotating around the star.
    mapItem = new RwaMapItem(QPointF(item->getCoordinates()[0],item->getCoordinates()[1]), item, RWAPOSITIONTYPE_ASSET, assetMarkerPixmap(item, RWAPOSITIONTYPE_ASSET, isActive));
    mapItem->setAllowTouches(true);
    assetLayer->addGeometry(mapItem);

    if(item->getMoveFromStartPosition())
    {
        if(assetStartPointsVisible)
        {
            mapItem = new RwaMapItem(QPointF(item->getStartPosition()[0], item->getStartPosition()[1]), item, RWAPOSITIONTYPE_ASSETSTARTPOINT, assetMarkerPixmap(item, RWAPOSITIONTYPE_ASSETSTARTPOINT, isActive));
            mapItem->setAllowTouches(true);
            assetLayer->addGeometry(mapItem);
        }

        RwaTrajectory *trajectory = new RwaTrajectory(item, isActive ? selectedTrajectoryPen : trajectoryPen);
        trajectory->setEndpoints(QPointF(item->getStartPosition()[0], item->getStartPosition()[1]),
                                 QPointF(item->getCoordinates()[0], item->getCoordinates()[1]));
        assetTrajectoryLayer->addGeometry(trajectory);

        if(backend->isSimulationRunning() && assetMovingPointVisible)
        {
            // currently sounding location of asset
            QPointF tmp = QPointF(item->getCurrentPosition()[0], item->getCurrentPosition()[1]);
            mapItem = new RwaMapItem(tmp, item, RWAPOSITIONTYPE_CURRENTASSETPOSITION, assetMarkerPixmap(item, RWAPOSITIONTYPE_CURRENTASSETPOSITION, isActive));
            mapItem->setAllowTouches(false);
            assetLayer->addGeometry(mapItem);
        }
    }

    if(item->getChannelRadius() > 0 && RwaAsset1::playbackTypeHasChannelPositions(item->getPlaybackType()))
    {
        int32_t channelCount = RwaAsset1::channelCountForPlaybackType(item->getPlaybackType());
        for(int32_t i = 0; i < channelCount; i++)
        {
            mapItem = new RwaMapItem(QPointF(item->channelcoordinates[i][0], item->channelcoordinates[i][1]), item, RWAPOSITIONTYPE_ASSETCHANNEL, assetMarkerPixmap(item, RWAPOSITIONTYPE_ASSETCHANNEL, isActive), i);
            assetLayer->addGeometry(mapItem);
        }
    }

    if((item->getPlaybackType() == RWAPLAYBACKTYPE_BINAURALSPACE) && assetReflectionsVisible)
    {
        for(int i = 0;i < item->getReflectionCount(); i++)
        {
            if(i == item->currentReflection)
                mapItem = new RwaMapItem(QPointF(item->reflectioncoordinates[i][0], item->reflectioncoordinates[i][1]), item, RWAPOSITIONTYPE_REFLECTIONPOSITION, assetReflectionLayer->getActivePixmap(), i);
            else
                mapItem = new RwaMapItem(QPointF(item->reflectioncoordinates[i][0], item->reflectioncoordinates[i][1]), item, RWAPOSITIONTYPE_REFLECTIONPOSITION, assetReflectionLayer->getPassivePixmap(), i);

            assetReflectionLayer->addGeometry(mapItem);

            if(isActive)
                mapItem->setVisible(true);
            else
                mapItem->setVisible(false);
        }
    }
}

void RwaGraphicsView::drawEntity(RwaEntity *entity, bool isActive)
{
    QmapPoint* newPlace;

    if(isActive)
        newPlace = new QmapPoint(entity->getCoordinates()[0], entity->getCoordinates()[1], entityLayer->getActivePixmap(), entity);
    else
        newPlace = new QmapPoint(entity->getCoordinates()[0], entity->getCoordinates()[1], entityLayer->getPassivePixmap(), entity);

    entityLayer->addGeometry(newPlace);
}

void RwaGraphicsView::redrawAssets()
{
    if(!currentScene)
        return;

    // always clear the layers: hidden layers still hit-test their geometries,
    // so leftovers would keep raw pointers to possibly deleted assets
    assetLayer->clearGeometries();
    assetReflectionLayer->clearGeometries();
    assetTrajectoryLayer->clearGeometries();

    if(assetsVisible && !onlyAssetsOfCurrentStateVisible)
    {
        RwaState *state;
        RwaAsset1 *item;

        foreach (state, currentScene->getStates())
        {
            foreach (item, state->getAssets())
            {
                if(item == currentAsset)
                    drawAsset(item, 1);
                else
                    drawAsset(item, 0);
            }
        }
    }

    if(assetsVisible && onlyAssetsOfCurrentStateVisible)
        redrawAssetsOfCurrentState();
}

// Moves a marker only when the model position differs from the one it shows,
// so a tick that changed nothing repaints nothing.
static void moveMarkerTo(QmapPoint *point, const std::vector<double> &position)
{
    if(position.size() < 2)
        return;
    const QPointF target(position[0], position[1]);
    if(point->coordinate() == target)
        return;
    point->setCoordinate(target);
}

/**
 * Called on every tick of the simulation: the runtime moved travelling assets
 * and rotated channels, and a drag may have moved anything. The markers follow
 * the model in place. Adding and removing markers (assets added or removed,
 * simulation started or stopped) stays with redrawAssets().
 */
void RwaGraphicsView::updateAssetPositions()
{
    for(Geometry *geometry : assetLayer->geometries)
    {
        RwaMapItem *point = static_cast<RwaMapItem *>(geometry);
        RwaAsset1 *asset = static_cast<RwaAsset1 *>(point->data);
        if(!asset)
            continue;
        switch(point->getRwaType())
        {
            case RWAPOSITIONTYPE_ASSET:
                moveMarkerTo(point, asset->getCoordinates());
                break;
            case RWAPOSITIONTYPE_ASSETSTARTPOINT:
                moveMarkerTo(point, asset->getStartPosition());
                break;
            case RWAPOSITIONTYPE_CURRENTASSETPOSITION:
                moveMarkerTo(point, asset->getCurrentPosition());
                break;
            case RWAPOSITIONTYPE_ASSETCHANNEL:
                moveMarkerTo(point, asset->channelcoordinates[point->getChannel()]);
                break;
            default:
                break;
        }
    }

    for(Geometry *geometry : assetReflectionLayer->geometries)
    {
        RwaMapItem *point = static_cast<RwaMapItem *>(geometry);
        RwaAsset1 *asset = static_cast<RwaAsset1 *>(point->data);
        if(asset && point->getRwaType() == RWAPOSITIONTYPE_REFLECTIONPOSITION)
            moveMarkerTo(point, asset->reflectioncoordinates[point->getChannel()]);
    }

    updateTrajectories();
}

void RwaGraphicsView::updateTrajectories()
{
    for(Geometry *geometry : assetTrajectoryLayer->geometries)
    {
        RwaTrajectory *trajectory = static_cast<RwaTrajectory *>(geometry);
        RwaAsset1 *asset = static_cast<RwaAsset1 *>(trajectory->getRwaItem());
        if(!asset)
            continue;
        trajectory->setEndpoints(QPointF(asset->getStartPosition()[0], asset->getStartPosition()[1]),
                                 QPointF(asset->getCoordinates()[0], asset->getCoordinates()[1]));
    }
}

QPixmap *RwaGraphicsView::assetMarkerPixmap(RwaAsset1 *asset, int rwaType, bool selected)
{
    switch(rwaType)
    {
        case RWAPOSITIONTYPE_ASSET:
            if(asset->getMoveFromStartPosition() || asset->getAutoRotate())
                return selected ? &selectedAnchorPixmap : assetLayer->getPixmap4();
            return selected ? assetLayer->getActivePixmap() : assetLayer->getPassivePixmap();
        case RWAPOSITIONTYPE_CURRENTASSETPOSITION:
            return selected ? assetLayer->getActivePixmap() : assetLayer->getPassivePixmap();
        case RWAPOSITIONTYPE_ASSETCHANNEL:
            return selected ? &selectedChannelPixmap : assetLayer->getPixmap3();
        case RWAPOSITIONTYPE_ASSETSTARTPOINT:
            return selected ? &selectedStartPointPixmap : assetLayer->getPixmap5();
        default:
            return assetLayer->getPassivePixmap();
    }
}

RwaMapItem *RwaGraphicsView::findAssetItem(RwaAsset1 *asset, int rwaType, int channel)
{
    GeometryLayer *layer = (rwaType == RWAPOSITIONTYPE_REFLECTIONPOSITION) ? assetReflectionLayer : assetLayer;
    for(Geometry *geometry : layer->geometries)
    {
        RwaMapItem *point = static_cast<RwaMapItem *>(geometry);
        if(point->data == asset && point->getRwaType() == rwaType && point->getChannel() == channel)
            return point;
    }
    return nullptr;
}

void RwaGraphicsView::redrawRadiusOfCurrentState()
{
    if(!currentState)
        return;

    stateRadiusLayer->clearGeometries();
    if(currentState->isGpsState)
        drawArea(currentState, stateRadiusLayer);
}

void RwaGraphicsView::redrawAssetsOfCurrentState()
{
    if(!currentState)
        return;

    assetLayer->clearGeometries();
    assetReflectionLayer->clearGeometries();
    assetTrajectoryLayer->clearGeometries();

    if(currentState->getAssets().empty())
        return;

    RwaAsset1 *item;

    foreach (item, currentState->getAssets())
    {
        if(item == currentAsset)
            drawAsset(item, 1);
        else
            drawAsset(item, 0);
    }
}

void RwaGraphicsView::redrawScenes()
{
    scenesLayer->clearGeometries();
    int currentLevel = currentScene->getLevel();
    RwaScene *scene;
    foreach (scene, backend->getScenes())
    {
        if(scene->getLevel() == currentLevel)
        {
            if(scene == currentScene)
                drawScene(scene);
        }
    }
}

void RwaGraphicsView::redrawStates()
{
    if(backend->logOther)
        qDebug();

    statesLayer->clearGeometries();
    RwaState *state;
    foreach (state, currentScene->getStates())
    {
         if(state != currentState)
            drawState(state);
         else
            drawState(state, 1);
    }
}

void RwaGraphicsView::resizeSceneRadii()
{
    for (int j=0; j<sceneRadiusLayer->geometries.count(); j++)
    {
        QmapPoint *point1 = static_cast<QmapPoint *>(statesLayer->geometries.at(j));
        point1->setVisible(true);
    }
}

void RwaGraphicsView::redrawSceneRadii()
{
    sceneRadiusLayer->clearGeometries();
    RwaScene *scene;
    int currentLevel = currentScene->getLevel();
    foreach (scene, backend->getScenes())
    {
         if(scene->getLevel() == currentLevel)
         {
            if(scene == currentScene)
                drawArea(scene, sceneRadiusLayer, true);
            else
                drawArea(scene, sceneRadiusLayer, false);
         }
    }
}

void RwaGraphicsView::redrawStateRadii()
{
    if(backend->logOther)
        qDebug();
    if(!currentScene)
        return;

    stateRadiusLayer->clearGeometries();
    RwaState *state;
    RwaScene *scene;
    int currentLevel = currentScene->getLevel();
    foreach (scene, backend->getScenes())
    {
        if(scene->getLevel() == currentLevel)
        {
            foreach (state, scene->getStates())
            {
                if(state->isGpsState)
                {
                     if(scene == currentScene)
                        drawArea(state, stateRadiusLayer, true);
                     else
                         drawArea(state, stateRadiusLayer, false);
                }
            }
        }
    }
}

void RwaGraphicsView::redrawEntities()
{
    currentEntityPoint = nullptr;
    entityLayer->clearGeometries();
    for (int i=0; i<backend->simulator->entities.count(); i++)
    {
        RwaEntity *entity = backend->simulator->entities.at(i);
        if(!entity)
            return;

        drawEntity(entity, true);
    }
}

void RwaGraphicsView::setEntityCoordinates2CurrentScene()
{
    currentEntityPoint = nullptr;
    entityLayer->clearGeometries();
    for (int i=0; i<backend->simulator->entities.count(); i++)
    {
        RwaEntity *entity = backend->simulator->entities.at(i);
        if(!entity)
            return;

        entity->setCoordinates(currentScene->getCoordinates());
        drawEntity(entity, true);
    }
}

void RwaGraphicsView::setEntityCoordinates2CurrentState()
{
    currentEntityPoint = nullptr;
    entityLayer->clearGeometries();
    for (int i=0; i<backend->simulator->entities.count(); i++)
    {
        RwaEntity *entity = backend->simulator->entities.at(i);
        if(!entity)
            return;

        entity->setCoordinates(currentState->getCoordinates());
        drawEntity(entity, true);
    }
}
