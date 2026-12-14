#include "Geometry.hpp"
#include <cmath>
int main(){
    cv::Mat d(1,3,CV_16UC1);d.at<uint16_t>(0,0)=1000;d.at<uint16_t>(0,1)=2000;d.at<uint16_t>(0,2)=0;
    auto a=worldPoint(d,{0,0,.1,.1},0,0),b=worldPoint(d,{0,0,.1,.1},1,0);
    if(!a||!b||std::abs(cv::norm(*b-*a)-std::sqrt(1.04))>1e-9||worldPoint(d,{0,0,.1,.1},2,0))return 1;
    cv::Mat color(1,3,CV_8UC3,cv::Scalar(10,20,30));
    ColorRegistration r;r.width=3;r.height=1;r.coordinates={{0,0},{0,0},{512,0}};r.shifts.resize(3000);
    auto mapped=registerColor(d,color,r);
    if(mapped.empty()||mapped.at<cv::Vec3b>(0,0)!=cv::Vec3b(10,20,30)||mapped.at<cv::Vec3b>(0,1)!=cv::Vec3b(0,0,0))return 2;
    r.coordinates[0]={0,-1};mapped=registerColor(d,color,r);if(mapped.at<cv::Vec3b>(0,0)!=cv::Vec3b(0,0,0))return 3;
    return 0;
}
