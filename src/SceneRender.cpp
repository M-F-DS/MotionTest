#include "MotionScene.hpp"
#include "GizmoFrame.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace motiontest {
namespace {
constexpr float pi=3.14159265358979323846f;

/**
 * @brief Store a simple 3D point or direction.
 */
struct Vector3 {float x,y,z;};

/**
 * @brief Add two points or directions together, one axis at a time.
 */
Vector3 operator+(Vector3 a,Vector3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}

/**
 * @brief Make a vector larger or smaller by multiplying every coordinate.
 */
Vector3 operator*(Vector3 a,float f){return {a.x*f,a.y*f,a.z*f};}

/**
 * @brief Measure how much two directions point the same way.
 * A positive result means mostly the same direction, zero means perpendicular, and a negative result means mostly opposite.
 */
float dot(Vector3 a,Vector3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}

/**
 * @brief Keep a number within an allowed range.
 */
float clampFloat(float n,float lo,float hi){return std::max(lo,std::min(hi,n));}

/**
 * @brief Store a tiny letter as seven rows of five on-or-off pixels.
 * Each bit represents one square, which avoids loading a font file into the Wii U.
 */
struct Glyph {char c; uint8_t rows[7];};
const Glyph glyphs[]={
{'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},
{'C',{14,17,16,16,16,17,14}},{'D',{30,17,17,17,17,17,30}},
{'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},
{'G',{14,17,16,23,17,17,14}},{'H',{17,17,17,31,17,17,17}},
{'I',{31,4,4,4,4,4,31}},{'J',{7,2,2,2,18,18,12}},
{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
{'M',{17,27,21,21,17,17,17}},{'N',{17,25,21,19,17,17,17}},
{'O',{14,17,17,17,17,17,14}},{'P',{30,17,17,30,16,16,16}},
{'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},
{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
{'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},
{'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},
{'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},
{'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},
{'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},
{'4',{2,6,10,18,31,2,2}},{'5',{31,16,16,30,1,1,30}},
{'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},
{'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,1,14}},
{' ',{0,0,0,0,0,0,0}},{':',{0,4,4,0,4,4,0}},
{'-',{0,0,0,31,0,0,0}},{'.',{0,0,0,0,0,6,6}},
{'/',{1,1,2,4,8,16,16}},{'[',{14,8,8,8,8,8,14}},
{']',{14,2,2,2,2,2,14}},{'+',{0,4,4,31,4,4,0}},
{'=',{0,0,31,0,31,0,0}},{'?',{14,17,1,2,4,0,4}},{'>',{16,8,4,2,4,8,16}},
};
using Vert = GPUVertex;

/**
 * @brief Add three colored corners to the list that will be drawn by the GPU.
 */
static void appendTriangle(std::vector<Vert>& v,const Vert& a,const Vert& b,const Vert& c){
    v.push_back(a);v.push_back(b);v.push_back(c);
}

/**
 * @brief Convert a position measured in screen pixels into GX2 clip coordinates.
 * The GPU expects coordinates from -1 to +1 across the visible screen, so the pixel positions must be scaled.
 */
static Vert makeScreenVertex(float x,float y,float r,float g,float b){
    Vert v{};
    v.clip[0]=2.f*x/float(kWidth)-1.f;
    v.clip[1]=1.f-2.f*y/float(kHeight);
    v.clip[2]=.5f;v.clip[3]=1.f;
    v.color[0]=r;v.color[1]=g;v.color[2]=b;v.color[3]=1.f;
    return v;
}

/**
 * @brief Create a flat rectangle using two triangles.
 */
static void appendRectangle(std::vector<Vert>& v,float x,float y,float w,float h,float r,float g,float b){
    Vert a=makeScreenVertex(x,y,r,g,b),bb=makeScreenVertex(x+w,y,r,g,b);
    Vert c=makeScreenVertex(x+w,y+h,r,g,b),d=makeScreenVertex(x,y+h,r,g,b);
    appendTriangle(v,a,bb,c);appendTriangle(v,a,c,d);
}

/**
 * @brief Draw text from the tiny built-in font.
 * Neighboring lit font pixels are merged into one rectangle where possible, reducing the triangles sent to the GPU.
 */
static void appendText(std::vector<Vert>& v,int x,int y,const char* str,float r,float g,float b,int scale=2){
    for(;*str;str++,x+=6*scale){
        char c=*str;
        if(c>='a'&&c<='z')c=char(c-'a'+'A');
        const Glyph* f=nullptr;
        for(const auto& g:glyphs)if(g.c==c){f=&g;break;}
        if(!f)continue;

        for(int row=0;row<7;++row){
            for(int col=0;col<5;){
                if(!(f->rows[row]&(1<<(4-col)))){++col;continue;}
                const int begin=col;
                do { ++col; } while(col<5 && (f->rows[row]&(1<<(4-col))));
                appendRectangle(v,float(x+begin*scale),float(y+row*scale),
                          float((col-begin)*scale),float(scale),r,g,b);
            }
        }
    }
}

/**
 * @brief Describe a world point relative to the player’s camera.
 * The dot product measures how far the point lies to the camera’s right, above it, and ahead of it.
 */
static Vector3 transformIntoCameraSpace(Vector3 p,Vector3 eye,Vector3 forward,Vector3 right,Vector3 up){
    Vector3 rel={p.x-eye.x,p.y-eye.y,p.z-eye.z};
    return {dot(rel,right),dot(rel,up),dot(rel,forward)};
}

/**
 * @brief Project a three-dimensional world point onto the screen.
 * The 0.89 value controls the horizontal field of view, and 0.075 places the near clipping plane just in front of the camera.
 * The aspect ratio prevents circles and cubes from being stretched on a 1280 by 720 display.
 */
static Vert makeWorldVertex(Vector3 p,Vector3 eye,Vector3 f,Vector3 r,Vector3 u,
                        float red,float green,float blue){
    const Vector3 c=transformIntoCameraSpace(p,eye,f,r,u);
    Vert v{};

    v.clip[0]=c.x/.89f;
    v.clip[1]=c.y/(.89f*(float(kHeight)/float(kWidth)));
    v.clip[2]=c.z-.075f;
    v.clip[3]=c.z;
    v.color[0]=red;v.color[1]=green;v.color[2]=blue;v.color[3]=1.f;
    return v;
}

/**
 * @brief Draw a thick line and optionally add a triangular arrowhead.
 */
static void appendArrowLine(std::vector<Vert>& dst,float x0,float y0,float x1,float y1,
                    float width,float r,float g,float b,bool arrow){
    const float dx=x1-x0,dy=y1-y0;
    const float length=std::sqrt(dx*dx+dy*dy);
    if(length<1.f)return;
    const float nx=-dy/length*width*.5f,ny=dx/length*width*.5f;
    const Vert a=makeScreenVertex(x0+nx,y0+ny,r,g,b),
               bb=makeScreenVertex(x0-nx,y0-ny,r,g,b),
               c=makeScreenVertex(x1-nx,y1-ny,r,g,b),
               d=makeScreenVertex(x1+nx,y1+ny,r,g,b);
    appendTriangle(dst,a,bb,c);appendTriangle(dst,a,c,d);
    if(arrow){
        const float ux=dx/length,uy=dy/length;
        const Vert tip=makeScreenVertex(x1+ux*7.f,y1+uy*7.f,r,g,b),
                   left=makeScreenVertex(x1-ux*10.f+nx*2.5f,y1-uy*10.f+ny*2.5f,r,g,b),
                   right=makeScreenVertex(x1-ux*10.f-nx*2.5f,y1-uy*10.f-ny*2.5f,r,g,b);
        appendTriangle(dst,tip,left,right);
    }
}

/**
 * @brief Tilt the small controller display slightly so its three axes are easy to see.
 */
static Vector3 rotateForGizmoView(Vector3 p,float yaw,float pitch){
    float cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    Vector3 y={p.x*cy+p.z*sy,p.y,-p.x*sy+p.z*cy};
    return {y.x,y.y*cp-y.z*sp,y.y*sp+y.z*cp};
}

/**
 * @brief Draw the golden controller cube, its XYZ arrows, and its purple acceleration arrow.
 * Every arrow begins in the cube’s center and rotates with the controller’s measured orientation.
 */
static void appendOrientationGizmo(std::vector<Vert>& dst,const MotionOrientation& attitude,
                         float anchorYaw,float anchorPitch){

    // Place the small 3D display near the upper-right corner. These values are pixel distances, not metres in the 3D world.
    constexpr float cx=float(kWidth)-148.f,cy=175.f;
    constexpr float viewYaw=-.56f,viewPitch=.30f;
    // Rotate one controller-local direction into the calibrated camera reference before drawing it.
    const auto orient=[&](Vector3 v){
        const SensorVector local=attitude.rotate({v.x,v.y,v.z});
        const SensorVector world=alignWithCalibratedCamera(local,anchorYaw,anchorPitch);
        return rotateForGizmoView({world.x,world.y,world.z},viewYaw,viewPitch);
    };
    // Points farther away look smaller. The 205 value is the display scale in pixels, and the 5.3 offset keeps the little cube in front of its imaginary HUD camera.
    // Scale a 3D point into the little two-dimensional view in the upper-right corner.
    const auto project=[&](Vector3 p){
        const float s=205.f/(5.3f+p.z);
        return Vector3{cx+p.x*s,cy-p.y*s,p.z};
    };
    Vector3 p[8],xy[8];
    for(int i=0;i<8;++i){
        p[i]=orient({(i&1)?1.f:-1.f,(i&2)?1.f:-1.f,(i&4)?1.f:-1.f});
        xy[i]=project(p[i]);
    }
    struct Face {int ids[4];float depth;int id;};
    Face faces[6]={{{0,2,6,4},0,0},{{1,5,7,3},0,1},{{0,4,5,1},0,2},
                   {{2,3,7,6},0,3},{{0,1,3,2},0,4},{{4,6,7,5},0,5}};
    for(auto& face:faces)for(int id:face.ids)face.depth+=p[id].z*.25f;
    // Draw the far faces first so nearby faces cover the parts that should be hidden.
    std::sort(std::begin(faces),std::end(faces),[](const Face& a,const Face& b){return a.depth>b.depth;});

    for(const auto& face:faces){
        const float rr=(185+face.id%3*25)/255.f,gg=(157+face.id%2*35)/255.f,
                    bb=(67+face.id%4*12)/255.f;
        Vert a=makeScreenVertex(xy[face.ids[0]].x,xy[face.ids[0]].y,rr,gg,bb);
        Vert b=makeScreenVertex(xy[face.ids[1]].x,xy[face.ids[1]].y,rr,gg,bb);
        Vert c=makeScreenVertex(xy[face.ids[2]].x,xy[face.ids[2]].y,rr,gg,bb);
        Vert d=makeScreenVertex(xy[face.ids[3]].x,xy[face.ids[3]].y,rr,gg,bb);
        appendTriangle(dst,a,b,c);appendTriangle(dst,a,c,d);
    }

    const SensorVector accel=attitude.acceleration();
    const Vector3 forceEnd=project(orient({accel.x*2.2f,accel.y*2.2f,accel.z*2.2f}));
    appendArrowLine(dst,cx,cy,forceEnd.x,forceEnd.y,5.5f,.77f,.41f,1.f,true);
    struct Axis {Vector3 direction;char name;float red,green,blue;};
    const Axis axes[3]={
        {{1.f,0.f,0.f},'X',1.f,.37f,.35f},
        {{0.f,1.f,0.f},'Y',.48f,1.f,.49f},
        {{0.f,0.f,1.f},'Z',.31f,.75f,1.f}
    };
    for(const Axis& a:axes){
        const Vector3 end=project(orient(a.direction*2.8f));
        appendArrowLine(dst,cx,cy,end.x,end.y,3.5f,a.red,a.green,a.blue,true);
        const float labelX=clampFloat(end.x+((end.x>=cx)?8.f:-17.f),992.f,float(kWidth)-30.f);
        const float labelY=clampFloat(end.y+((end.y>=cy)?6.f:-17.f),51.f,274.f);
        char name[]={a.name,0};
        appendText(dst,int(labelX),int(labelY),name,a.red,a.green,a.blue,2);
    }
}
}

/**
 * @brief Draw the sky first, then the checkerboard floor, cubes, interface, and calibration prompt.
 * The 42-metre floor has one-metre alternating squares.
 * All shapes are GPU triangles, which avoids drawing every pixel on the CPU.
 */
void Scene::buildGpuScene(std::vector<GPUVertex>& verts) const{
    verts.clear();verts.reserve(17000);

    GPUVertex a=makeScreenVertex(0,0,.51f,.74f,.85f),
              b=makeScreenVertex(kWidth,0,.51f,.74f,.85f);
    GPUVertex c=makeScreenVertex(kWidth,kHeight,.16f,.18f,.22f),
              d=makeScreenVertex(0,kHeight,.16f,.18f,.22f);
    appendTriangle(verts,a,b,c);appendTriangle(verts,a,c,d);

    const Vector3 eye={cameraPositionX_,2.f,cameraPositionZ_};
    const float cy=std::cos(cameraYawRadians_),sy=std::sin(cameraYawRadians_),cp=std::cos(cameraPitchRadians_),sp=std::sin(cameraPitchRadians_);
    const Vector3 forward={sy*cp,sp,cy*cp}, right={cy,0,-sy}, up={-sy*sp,cp,-cy*sp};

    // The floor extends 21 metres in each direction, producing 42 one-metre squares per side. The grid needs 43 corner positions because adjacent squares share their edges.
    constexpr int gridSide=43;
    Vert row0[gridSide],row1[gridSide];
    // Project one row of floor corners and reuse it for every square in that row.
    auto projectRow=[&](Vert (&row)[gridSide],int zi){
        const float z=float(zi-21);
        for(int xi=0;xi<gridSide;++xi)
            row[xi]=makeWorldVertex({float(xi-21),0.f,z},eye,forward,right,up,0,0,0);
    };
    projectRow(row0,0);
    constexpr float blue[3]={.084f,.172f,.312f};
    constexpr float orange[3]={.574f,.319f,.165f};
    for(int iz=0;iz<42;++iz){
        projectRow(row1,iz+1);
        for(int ix=0;ix<42;++ix){
            const Vert& aa=row0[ix],&bb=row0[ix+1],
                      &cc=row1[ix+1],&dd=row1[ix];
            if(aa.clip[3]<=.075f && bb.clip[3]<=.075f &&
               cc.clip[3]<=.075f && dd.clip[3]<=.075f) continue;
            const float* col=(((ix^iz)&1)!=0)?orange:blue;
            Vert quad[4]={aa,bb,cc,dd};
            for(Vert& t:quad){
                t.color[0]=col[0];t.color[1]=col[1];t.color[2]=col[2];
            }
            appendTriangle(verts,quad[0],quad[1],quad[2]);
            appendTriangle(verts,quad[0],quad[2],quad[3]);
        }
        for(int xi=0;xi<gridSide;++xi)row0[xi]=row1[xi];
    }

    struct Order {int i;float d;};Order order[5];
    for(int i=0;i<5;++i){float dx=targetCubes_[i].x-cameraPositionX_,dz=targetCubes_[i].z-cameraPositionZ_;
        order[i]={i,dx*dx+dz*dz};}
    // The scene uses far-to-near drawing in place of a depth buffer for these five simple cubes.
    std::sort(std::begin(order),std::end(order),[](auto a,auto b){return a.d>b.d;});
    constexpr int ids[6][4]={{0,2,6,4},{1,5,7,3},{0,4,5,1},
                              {2,3,7,6},{0,1,3,2},{4,6,7,5}};
    const Vector3 normals[6]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
    const float shades[6]={.66f,.83f,.42f,1.f,.72f,.87f};
    for(const auto& o:order){
        const Cube& cube=targetCubes_[o.i];Vector3 corners[8];
        for(int j=0;j<8;++j)corners[j]={cube.x+((j&1)?.5f:-.5f)*cube.sx,
                                        (j&2)?cube.sy:0,cube.z+((j&4)?.5f:-.5f)*cube.sz};
        struct Visible {int face;float d;};Visible faces[6];int count=0;
        for(int k=0;k<6;++k){
            const Vector3 delta={eye.x-corners[ids[k][0]].x,eye.y-corners[ids[k][0]].y,
                            eye.z-corners[ids[k][0]].z};
            if(dot(delta,normals[k])<=0)continue;
            Vector3 middle{};for(int j=0;j<4;++j)middle=middle+corners[ids[k][j]];
            middle=middle*.25f;middle={middle.x-eye.x,middle.y-eye.y,middle.z-eye.z};
            faces[count++]={k,dot(middle,forward)};
        }
        for(int i=1;i<count;++i){
            const Visible x=faces[i];int j=i;
            while(j>0 && faces[j-1].d<x.d){faces[j]=faces[j-1];--j;}
            faces[j]=x;
        }
        for(int k=0;k<count;++k){
            int face=faces[k].face;
            float shade=shades[face],hue=float(o.i)*.08f;
            GPUVertex v[4];for(int j=0;j<4;++j)
                v[j]=makeWorldVertex(corners[ids[face][j]],eye,forward,right,up,
                    (238.f-38.f*hue)*shade/255.f,(212.f+12.f*hue)*shade/255.f,
                    (106.f+47.f*hue)*shade/255.f);
            appendTriangle(verts,v[0],v[1],v[2]);appendTriangle(verts,v[0],v[2],v[3]);
        }
    }

    appendRectangle(verts,14,14,442,135,.035f,.062f,.11f);
    const char* labels[]={"LOOK SENSITIVITY", "LOOK ACCELERATION", "GYRO SENSITIVITY", "GYRO SMOOTHING"};
    const int values[]={settings_.lookSensitivity,settings_.lookAcceleration,settings_.gyroSensitivity,settings_.gyroSmoothing};
    for(int i=0;i<4;++i){
        int y=28+i*28;
        appendText(verts,28,y,i==selectedSettingIndex_?">":"-",i==selectedSettingIndex_?1.f:.52f,i==selectedSettingIndex_?.83f:.59f,.45f);
        appendText(verts,48,y,labels[i],i==selectedSettingIndex_?.98f:.78f,i==selectedSettingIndex_?.95f:.84f,i==selectedSettingIndex_?.79f:.89f);
        char value[12];std::snprintf(value,sizeof(value),"%d",values[i]);
        appendText(verts,375,y,value,1,.83f,.41f);
    }

    const float cx=kWidth*.5f, centerY=kHeight*.5f;
    appendRectangle(verts,cx-12,centerY-1,9,2,.96f,.97f,.95f);
    appendRectangle(verts,cx+3,centerY-1,9,2,.96f,.97f,.95f);
    appendRectangle(verts,cx-1,centerY-12,2,9,.96f,.97f,.95f);
    appendRectangle(verts,cx-1,centerY+3,2,9,.96f,.97f,.95f);
    appendRectangle(verts,975,14,289,295,.035f,.062f,.11f);
    appendOrientationGizmo(verts,orientation_,gizmoAnchorYaw_,gizmoAnchorPitch_);
    const SensorVector accel=orientation_.acceleration();

    appendRectangle(verts,8,kHeight-58,kWidth-16,53,.028f,.048f,.084f);
    char status[100];
    std::snprintf(status,sizeof(status),"%s / MOTION %s / CALIBRATION %s",
        previousControllerChannel_==-1?"GAMEPAD":"BLUETOOTH PAD",
        motionActive_?"OK":"WAIT",
        orientation_.calibrated()?"READY":"WAIT");
    appendText(verts,20,kHeight-51,status,motionActive_?.60f:1.f,motionActive_?.92f:.67f,.62f);

    const SensorVector g=orientation_.angularVelocity();
    char axes[170];
    std::snprintf(axes,sizeof(axes),"GYRO XYZ: %+.1F %+.1F %+.1F DEG/S     ACC XYZ: %+.2F %+.2F %+.2F G",
        g.x*180.f/pi,g.y*180.f/pi,g.z*180.f/pi,accel.x,accel.y,accel.z);
    appendText(verts,20,kHeight-27,axes,.85f,.78f,1.f);
    if(!orientation_.calibrated()){

        appendRectangle(verts,350,245,580,150,.035f,.062f,.11f);
        appendText(verts,377,267,"PLACE CONTROLLER DOWN",1.f,.89f,.65f,3);
        appendText(verts,393,315,"KEEP IT STILL TO CALIBRATE",.77f,.9f,1.f,2);
        char counter[60];
        std::snprintf(counter,sizeof(counter),"CALIBRATION: %.1F S",orientation_.remaining());
        appendText(verts,489,353,counter,.91f,.72f,1.f,2);
    }

}
}
