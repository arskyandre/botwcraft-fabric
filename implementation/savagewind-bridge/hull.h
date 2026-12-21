// From the Cemu bridge (../botw-live-bridge/native_shapes.h), unchanged.
#pragma once
namespace hull {
constexpr uint32_t kPiecePoints = 256;   // the most points of one hull
// The faces of the convex hull of a piece's points, as triangles wound outward (the game's world). Every plane
// through three points that has all the others on one side is a face; the points on it, in order around their
// middle, are its outline. Slow in the number of points and so kept by the points' hash: a body that does not
// move costs it once.
static bool hullTriangles(const float* points,uint32_t n,std::vector<std::array<float,9>>& out){
    if(n<4||n>kPiecePoints)return false;
    double lo[3]{1e30,1e30,1e30},hi[3]{-1e30,-1e30,-1e30};
    for(uint32_t i=0;i<n;i++)for(int k=0;k<3;k++){lo[k]=std::min(lo[k],double(points[i*3+k]));hi[k]=std::max(hi[k],double(points[i*3+k]));}
    // About the middle of the points: with the world's large numbers a plane's offset loses its last digits
    // (route-196: 14 points gave 208 triangles, each face found again from every three of its corners).
    const double centre[3]{(lo[0]+hi[0])/2,(lo[1]+hi[1])/2,(lo[2]+hi[2])/2};
    const double extent=std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]}),eps=std::max(1e-3,2e-4*extent);
    std::vector<std::array<double,3>> v;v.reserve(n);
    for(uint32_t i=0;i<n;i++){
        std::array<double,3> p{points[i*3]-centre[0],points[i*3+1]-centre[1],points[i*3+2]-centre[2]};bool twin=false;
        for(const auto& q:v)if(std::abs(q[0]-p[0])<eps&&std::abs(q[1]-p[1])<eps&&std::abs(q[2]-p[2])<eps){twin=true;break;}
        if(!twin)v.push_back(p);
    }
    const size_t m=v.size();if(m<4)return false;
    using Set=std::array<uint64_t,kPiecePoints/64>;   // the points of one face
    std::vector<Set> faces;std::vector<size_t> face;std::vector<std::array<double,3>> flat,ring;const size_t before=out.size();
    auto dot=[](const double* a,const double* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    auto has=[](const Set& s,size_t q){return bool(s[q>>6]>>(q&63)&1);};
    for(size_t i=0;i<m;i++)for(size_t j=i+1;j<m;j++)for(size_t k=j+1;k<m;k++){
        bool known=false;for(const auto& f:faces)if(has(f,i)&&has(f,j)&&has(f,k)){known=true;break;}   // three corners of a face already made
        if(known)continue;
        double a[3],b[3],normal[3];for(int x=0;x<3;x++){a[x]=v[j][x]-v[i][x];b[x]=v[k][x]-v[i][x];}
        normal[0]=a[1]*b[2]-a[2]*b[1];normal[1]=a[2]*b[0]-a[0]*b[2];normal[2]=a[0]*b[1]-a[1]*b[0];
        double length=std::sqrt(dot(normal,normal));if(length<1e-2*std::sqrt(dot(a,a)*dot(b,b))||length<1e-12)continue;   // three points nearly in a line
        for(double& x:normal)x/=length;double d=dot(normal,v[i].data());
        bool above=false,below=false;
        for(size_t q=0;q<m&&!(above&&below);q++){double side=dot(normal,v[q].data())-d;if(side>eps)above=true;else if(side<-eps)below=true;}
        if(above&&below)continue;
        if(!above&&!below){out.resize(before);return false;}   // every point in one plane: no solid
        if(above){for(double& x:normal)x=-x;d=-d;}
        double middle[3]{};face.clear();Set set{};
        for(size_t q=0;q<m;q++)if(std::abs(dot(normal,v[q].data())-d)<=eps){face.push_back(q);set[q>>6]|=1ull<<(q&63);for(int x=0;x<3;x++)middle[x]+=v[q][x];}
        faces.push_back(set);
        for(double& x:middle)x/=double(face.size());
        double u[3],w[3],best=-1;
        for(size_t q:face){double r[3];for(int x=0;x<3;x++)r[x]=v[q][x]-middle[x];double l=dot(r,r);if(l>best){best=l;for(int x=0;x<3;x++)u[x]=r[x];}}
        if(best<=0)continue;
        const double reach=std::sqrt(best);for(double& x:u)x/=reach;
        w[0]=normal[1]*u[2]-normal[2]*u[1];w[1]=normal[2]*u[0]-normal[0]*u[2];w[2]=normal[0]*u[1]-normal[1]*u[0];
        // The face's outline: the convex hull of its points in the plane (Andrew's chain). A point within the
        // face or along one of its edges is no corner and drops out.
        flat.clear();ring.clear();
        for(size_t q:face){double r[3];for(int x=0;x<3;x++)r[x]=v[q][x]-middle[x];flat.push_back({dot(r,u),dot(r,w),double(q)});}
        std::sort(flat.begin(),flat.end());
        auto turn=[](const std::array<double,3>& o,const std::array<double,3>& a,const std::array<double,3>& b){return (a[0]-o[0])*(b[1]-o[1])-(a[1]-o[1])*(b[0]-o[0]);};
        for(int pass=0;pass<2;pass++){
            const size_t first=ring.size();
            for(size_t q=0;q<flat.size();q++){
                const auto& point=pass?flat[flat.size()-1-q]:flat[q];
                while(ring.size()>=first+2&&turn(ring[ring.size()-2],ring.back(),point)<=eps*reach)ring.pop_back();
                ring.push_back(point);
            }
            ring.pop_back();
        }
        for(size_t f=1;f+1<ring.size();f++){
            const auto& p0=v[size_t(ring[0][2])];const auto& p1=v[size_t(ring[f][2])];const auto& p2=v[size_t(ring[f+1][2])];
            double e1[3],e2[3],cr[3];for(int x=0;x<3;x++){e1[x]=p1[x]-p0[x];e2[x]=p2[x]-p0[x];}
            cr[0]=e1[1]*e2[2]-e1[2]*e2[1];cr[1]=e1[2]*e2[0]-e1[0]*e2[2];cr[2]=e1[0]*e2[1]-e1[1]*e2[0];
            if(dot(cr,cr)<1e-12)continue;   // no area
            std::array<float,9> triangle;const bool outward=dot(cr,normal)>0;const auto& second=outward?p1:p2;const auto& third=outward?p2:p1;
            for(int x=0;x<3;x++){triangle[x]=float(p0[x]+centre[x]);triangle[3+x]=float(second[x]+centre[x]);triangle[6+x]=float(third[x]+centre[x]);}
            out.push_back(triangle);
        }
    }
    if(faces.size()<4){out.resize(before);return false;}
    return true;
}
}
