// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "PointCloud.hpp"
#include <QWidget>
#include <QImage>
#include <QPointF>
#include <memory>
#include <vector>
class CloudView : public QWidget {
    std::shared_ptr<const cv::Mat> depth_;
    CloudCalibration calibration_;
    QImage image_;
    cv::Mat color_;
    bool rgbMode_=false;
    std::vector<float> zbuffer_;
    QPointF last_,pan_;
    double yaw_=0,pitch_=0,zoom_=1;
    int stride_=3,pointSize_=2;
    bool dirty_=true;
    size_t count_=0;
    void render();
protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
public:
    explicit CloudView(QWidget* parent=nullptr);
    void setFrame(std::shared_ptr<const cv::Mat> depth,CloudCalibration cal,const cv::Mat& color={});
    void setRgbMode(bool on){rgbMode_=on;dirty_=true;update();}
    void setStride(int value);
    void setPointSize(int value);
    void resetView();
    size_t pointCount()const{return count_;}
};
