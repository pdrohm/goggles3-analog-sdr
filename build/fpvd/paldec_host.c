/* SPDX-License-Identifier: AGPL-3.0-or-later
 * paldec_host.c — host test for paldec.c: paldec_host out_prefix file.iq ...
 * Env: PD_RHO, PD_BLEND, PD_REPS (timing loop), PD_OFF (ring skip bytes, default 0xA0000) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "paldec.h"
static pd_cap_t cap; static pd_field_t fld;
static uint8_t buf[0x200000]; static uint32_t canvas[640*360]; static uint8_t gray[PD_NFMAX*PD_W];
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int argc,char**argv){
    if(argc<3){fprintf(stderr,"usage: %s out_prefix file.iq ...\n",argv[0]);return 1;}
    pd_cfg_t cfg; pd_cfg_default(&cfg);
    if(getenv("PD_RHO")) cfg.rho_max=atof(getenv("PD_RHO"));
    if(getenv("PD_BLEND")) cfg.blend=atof(getenv("PD_BLEND"));
    if(getenv("PD_MINRMS")) cfg.min_rms=atof(getenv("PD_MINRMS"));
    int reps=getenv("PD_REPS")?atoi(getenv("PD_REPS")):1;
    size_t skip=getenv("PD_OFF")?strtoul(getenv("PD_OFF"),0,0):0xA0000;
    pd_field_init(&fld); char path[1024]; double tsum=0,tmax=0; int nt=0;
    for(int a=2;a<argc;a++){
        FILE*fp=fopen(argv[a],"rb"); if(!fp){perror(argv[a]);continue;}
        size_t len=fread(buf,1,sizeof buf,fp); fclose(fp);
        const char*nm=strrchr(argv[a],'/'); nm=nm?nm+1:argv[a]; char name[256]; snprintf(name,sizeof name,"%s",nm);
        char*dot=strstr(name,".iq"); if(dot)*dot=0;
        if(len<=skip) continue;
        uint32_t n=(uint32_t)((len-skip)/8);
        double t0=now(); for(int r=0;r<reps;r++) pd_decode((const int16_t*)(buf+skip),n,&cfg,&cap);
        double dt=(now()-t0)/reps; tsum+=dt; nt++; if(dt>tmax)tmax=dt;
        printf("%s %s sync=%s L=%.2f ph=%.0f lines=%d good=%d vsync score=%.2f row=%d blank=%.2fMHz amp=%.1f rms=%.1f rho=%.3f st=%d  %.2f ms\n",
            name,cap.is_pal?"PAL":"NTSC",cap.mode_freq?"freq":"amp",cap.L,cap.ph,cap.n_rows,cap.n_good,cap.vs_score,cap.vs_row,cap.blank,cap.amp,cap.rms,cap.rho,cap.status,dt);
        if(cap.status!=PD_OK){printf("   no carrier, skipped\n");continue;}
        snprintf(path,sizeof path,"%s_%s.f32",argv[1],name); fp=fopen(path,"wb"); fwrite(cap.img,4,(size_t)cap.n_rows*PD_W,fp); fclose(fp);
        double t1=now(); int w=pd_field_add(&fld,&cap,&cfg); double ta=now()-t1;
        if(!w) printf("   left out (rho=%.3f corr=%.2f off=%d)  add %.2f ms\n",cap.rho,fld.last_corr,fld.last_off,ta);
        else printf("   wrote %d rows  add %.2f ms\n",w,ta);
    }
    int filled=0; for(int r=0;r<fld.nf;r++) filled+=fld.have[r];
    float hi=pd_field_white(&fld);
    printf("field rows filled: %d / %d  hi=%.3f   decode avg %.2f ms max %.2f ms\n",filled,fld.nf,hi,tsum/(nt?nt:1),tmax);
    snprintf(path,sizeof path,"%s_field.f32",argv[1]); FILE*fp=fopen(path,"wb"); fwrite(fld.f,4,(size_t)fld.nf*PD_W,fp); fclose(fp);
    int rows=pd_field_gray(&fld,gray,-0.2f,hi);
    snprintf(path,sizeof path,"%s_field.pgm",argv[1]); fp=fopen(path,"wb"); fprintf(fp,"P5\n%d %d\n255\n",PD_W,rows); fwrite(gray,1,(size_t)rows*PD_W,fp); fclose(fp);
    for(int box=0;box<2;box++){
        double t0=now(); pd_field_blit(&fld,canvas,640,360,640,-0.2f,hi,box); double tb=now()-t0;
        snprintf(path,sizeof path,"%s_canvas%s.ppm",argv[1],box?"43":""); fp=fopen(path,"wb"); fprintf(fp,"P6\n640 360\n255\n");
        for(int i=0;i<640*360;i++){uint8_t g=canvas[i]&255; fputc(g,fp);fputc(g,fp);fputc(g,fp);} fclose(fp);
        printf("blit %.2f ms\n",tb);
    }
    return 0;
}
