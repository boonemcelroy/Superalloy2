/*
  Superalloy 2 — pastCandidates.cpp
  The Past voicing study (28 Nov 2026): THD and harmonics H2–H7 of a 1 kHz sine
  vs level, for René 41 at Below (D = 3), Onset (1) and the four Past candidates
  offered to the owner (A 0.5, B 0.35, C −0.25 — chosen, D −0.1).
  Build: g++ -std=c++20 -O2 -ISource tools/pastCandidates.cpp Source/TransformerEngine.cpp -o pastCandidates
  Run:   ./pastCandidates > curves.csv ; python3 tools/plotPastCandidates.py curves.csv docs
*/
#include "Channel2.h"
#include <cstdio>
#include <vector>
#include <complex>
#include <memory>
using namespace superalloy;
using cd = std::complex<double>;
static const double PI = design::kPi;
static cd bin (const std::vector<double>& x, double f, double fs){const size_t N=x.size();const double a0=0.35875,a1=0.48829,a2=0.14128,a3=0.01168;cd acc=0;double ws=0;for(size_t n=0;n<N;++n){double t=2*PI*n/(N-1);double w=a0-a1*cos(t)+a2*cos(2*t)-a3*cos(3*t);double ph=-2*PI*f*n/fs;acc+=w*x[n]*cd(cos(ph),sin(ph));ws+=w;}return 2.0*acc/ws;}
int main(){
  const double fs=176400; const int m=14; const double f=1000;
  auto bank=std::make_unique<MetalBank>();bank->prepare(fs);
  printf("d0,level,thd,h2,h3,h4,h5,h6,h7\n");
  for(double D:{3.0,1.0,0.5,0.35,-0.25,-0.1}){
    // the Onset slot is re-voiced to each candidate operating point D
    bank->gate[field::kOnset][m].prepare(m,fs,D);bank->makeup[field::kOnset][m]=1.0/sqrt(bank->pinkPower(m));
    for(double L=-42;L<=3.01;L+=1.5){
      Channel2 ch;ch.prepare(*bank,m);double A=pow(10,L/20);size_t ns=(size_t)(0.3*fs),nm=(size_t)(0.1*fs);std::vector<double>y;y.reserve(nm);
      for(size_t n=0;n<ns+nm;++n){double o=ch.process(A*cos(2*PI*f*n/fs));if(n>=ns)y.push_back(o);}
      double f1=abs(bin(y,f,fs));double h[10]={0};double s=0;for(int k=2;k<=9;++k){h[k]=abs(bin(y,k*f,fs))/f1;s+=h[k]*h[k];}
      printf("%.2f,%.1f,%.6e,%.6e,%.6e,%.6e,%.6e,%.6e,%.6e\n",D,L,sqrt(s),h[2],h[3],h[4],h[5],h[6],h[7]);
    }
  }
}
