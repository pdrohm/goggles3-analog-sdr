/* SPDX-License-Identifier: AGPL-3.0-or-later
 * fpv_host.c — host test for fpv.c: fpv_host out_prefix file.iq ...
 * Env: FPV_REPS (timing loop), FPV_OFF (ring skip bytes, default 0xA0000), FPV_CHUNK (feed size in steps),
 *      FPV_FOLD, FPV_HILB, FPV_POST, FPV_SIDE, FPV_LOWRMS, FPV_PERSIST, FPV_G1, FPV_G2, FPV_LANES, FPV_QUIET */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "fpv.h"
#include <pthread.h>
#include <unistd.h>
static fpv_t dec; static fpv_cap_t cap; static fpv_field_t fld;
static uint8_t buf[0x2000000]; static uint32_t canvas[640*360]; static uint8_t gray[FPV_NFMAX*FPV_W];
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static struct { long rows, good, st[3], vs, last_vs, nfsum, nfn; } S;
static FILE*rowfp,*pixfp;
#ifdef FPV_DEBUG
extern float fpv_dbg[8];
#else
static float fpv_dbg[8];
#endif
static fpv_sfield_t sfl; static FILE*sffp; static long sf_rows,sf_fields,sf_full,sf_ok; static float sf_sat;
static void stream_out(void*u,const fpv_row_t*r){(void)u; if(fpv_sfield_row(&sfl,r)){ sf_fields++; sf_rows+=sfl.rows_last; sf_full+=sfl.rows_last>=280; if(sffp){ fpv_field_blit_color(&sfl.fld,canvas,640,288,640,-0.2f,2.6f,0,sf_sat); for(int i=0;i<640*288;i++){fputc((canvas[i]>>16)&255,sffp);fputc((canvas[i]>>8)&255,sffp);fputc(canvas[i]&255,sffp);} } sf_ok+=sfl.c_ok; if(getenv("FPV_CDBG")){ double m=0; long k=0; for(int rr=30;rr<sfl.fld.nf-10;rr++) for(int i=0;i<FPV_CW;i++){ float u=sfl.fld.fu[rr*FPV_CW+i],v=sfl.fld.fv[rr*FPV_CW+i]; m+=u*u+v*v; k++; } printf("CDBG field %ld rows %d c_ok %d amp %.4f q %.2f fd %.0f chroma_rms %.4f\n",sf_fields,sfl.rows_last,sfl.c_ok,sfl.c_amp,sfl.c_q,sfl.c_fd,k?sqrt(m/k):0.0); } } if(pixfp) fwrite(r->pix,4,FPV_W,pixfp); if(rowfp) fprintf(rowfp,"%u %llu %d %d %d %d %.4f %.3f %d %.0f %.0f %.2f %.2f %.1f %.0f\n",r->line_no,(unsigned long long)r->t_end,r->frow,r->state,r->good,r->vsync,r->blank,r->amp,r->jump,fpv_dbg[0],fpv_dbg[1],fpv_dbg[2],fpv_dbg[3],fpv_dbg[4],fpv_dbg[5]); S.rows++; S.good+=r->good; S.st[r->state]++; if(r->vsync){ if(S.vs){S.nfsum+=(long)r->line_no-S.last_vs; S.nfn++;} S.vs++; S.last_vs=r->line_no; } }
/* FPV_ASYNC=1: colour front-end and row consumer as in the daemon, but in this thread (after each feed).
 * FPV_ASYNC=2: the same with two real threads. */
#define RQN 256
static fpv_row_t rq[RQN]; static volatile unsigned rq_wr, rq_rd; static int g_async; static volatile int g_stop; static long g_nocol;
static void rq_drain(int final){
    while(rq_rd!=__atomic_load_n(&rq_wr,__ATOMIC_SEQ_CST)){ fpv_row_t*r=&rq[rq_rd%RQN];
        if(r->c_pend){ int k=fpv_row_color(&dec,r); int tries=0;
            while(k<0&&g_async==2&&!final&&tries++<200){ usleep(100); k=fpv_row_color(&dec,r); }
            if(k<0){ if(!final&&g_async==1) return; r->c_pend=0; g_nocol++; } }
        stream_out(0,r); __atomic_store_n(&rq_rd,rq_rd+1,__ATOMIC_SEQ_CST); } }
static int g_nzlog; static double nz_sum[3]; static long nz_n[3];
static void stream_cb(void*u,const fpv_row_t*r){ if(g_nzlog){ if((r->line_no&1023u)==0&&g_nzlog>1) fprintf(stderr,"nz line=%u var=%.5f sel=%d\n",r->line_no,(double)dec.nz_var,dec.pf_sel); if(dec.nz_var>0){ nz_sum[dec.pf_sel]+=dec.nz_var; nz_n[dec.pf_sel]++; } }
    if(!g_async){ stream_out(u,r); return; }
    while(__atomic_load_n(&rq_wr,__ATOMIC_SEQ_CST)-__atomic_load_n(&rq_rd,__ATOMIC_SEQ_CST)>=RQN){ if(g_async==1){ fpv_chroma_poll(&dec); rq_drain(1); } else usleep(50); }
    rq[rq_wr%RQN]=*r; __atomic_store_n(&rq_wr,rq_wr+1,__ATOMIC_SEQ_CST); }
static void*th_chroma(void*a){(void)a; while(!g_stop){ if(!fpv_chroma_poll(&dec)) usleep(50); } fpv_chroma_poll(&dec); return 0; }
static void*th_rows(void*a){(void)a; while(!g_stop){ rq_drain(0); usleep(50); } return 0; }
static void chunk_cb(void*u,const fpv_row_t*r){fpv_cap_t*c=u; if(c->n<FPV_MAXROWS){c->rows[c->n]=*r; if(r->vsync)c->vs_idx=c->n-r->frow; c->n_good+=r->good; c->n++;}}
int main(int argc,char**argv){
    if(argc<3){fprintf(stderr,"usage: %s out_prefix file.iq ...\n",argv[0]);return 1;}
    fpv_cfg_t cfg; fpv_cfg_default(&cfg);
    /* picture tuning (v0.3): FPV_TUNE_V02=1 = the v0.2 picture */
    if(getenv("FPV_TUNE_V02")){ fpv_tune.cgate=0; fpv_tune.cbeta=1.6f; fpv_tune.ctc=1.0f; fpv_tune.cwide=0; fpv_tune.ygain=0; fpv_tune.ilace=0; }
    if(getenv("FPV_CGATE")) fpv_tune.cgate=atoi(getenv("FPV_CGATE")); if(getenv("FPV_CBETA")) fpv_tune.cbeta=(float)atof(getenv("FPV_CBETA"));
    if(getenv("FPV_CTC")) fpv_tune.ctc=(float)atof(getenv("FPV_CTC")); if(getenv("FPV_CMOT")) fpv_tune.cmot=(float)atof(getenv("FPV_CMOT")); if(getenv("FPV_CWIDE")) fpv_tune.cwide=atoi(getenv("FPV_CWIDE"));
    if(getenv("FPV_YGAIN")) fpv_tune.ygain=atoi(getenv("FPV_YGAIN")); if(getenv("FPV_ILACE")) fpv_tune.ilace=atoi(getenv("FPV_ILACE"));
    if(getenv("FPV_NZHI")) fpv_tune.nzhi=(float)atof(getenv("FPV_NZHI")); if(getenv("FPV_NZLO")) fpv_tune.nzlo=(float)atof(getenv("FPV_NZLO"));
    g_nzlog=getenv("FPV_NZLOG")?atoi(getenv("FPV_NZLOG")):0;
    #define ENVI(n,f) if(getenv(n)) cfg.f=atoi(getenv(n))
    #define ENVF(n,f) if(getenv(n)) cfg.f=(float)atof(getenv(n))
    ENVI("FPV_FOLD",fold); ENVI("FPV_HILB",hilb_t); ENVI("FPV_POST",post); ENVI("FPV_SIDE",side); ENVF("FPV_LOWRMS",low_rms);
    ENVF("FPV_G1",g1); ENVF("FPV_G2",g2); ENVI("FPV_LANES",lanes); ENVF("FPV_FOLDLO",fold_lo); ENVF("FPV_FOLDHI",fold_hi); ENVI("FPV_STD",force_std); ENVI("FPV_NOTCH",notch); ENVI("FPV_COLOR",color); ENVI("FPV_PHLIN",ph_lin); ENVI("FPV_PHIMP",ph_imp); ENVI("FPV_PHHOLD",ph_hold); ENVI("FPV_PHWIDE",ph_wide); ENVI("FPV_ASYNC",ch_async); g_async=cfg.ch_async; if(!cfg.color){cfg.ch_async=0;g_async=0;} ENVF("FPV_CDELAY",c_delay); ENVF("FPV_BETA",c_beta);
    float persist=getenv("FPV_PERSIST")?(float)atof(getenv("FPV_PERSIST")):1.0f;
    int reps=getenv("FPV_REPS")?atoi(getenv("FPV_REPS")):1, quiet=getenv("FPV_QUIET")!=0;
    int chunk=getenv("FPV_CHUNK")?atoi(getenv("FPV_CHUNK")):0;
    size_t skip=getenv("FPV_OFF")?strtoul(getenv("FPV_OFF"),0,0):0xA0000;
    fpv_init(&dec,&cfg,0,0); fpv_field_init(&fld); char path[1024]; double tsum=0,tmax=0; int nt=0; uint64_t nsamp=0;
    if(getenv("FPV_STREAM")){ /* one file, continuous: count rows only (FPV_ROWS=file: list of rows) */
        if(getenv("FPV_ROWS")) rowfp=fopen(getenv("FPV_ROWS"),"w");
        FILE*fp=fopen(argv[2],"rb"); size_t len=fread(buf,1,sizeof buf,fp); fclose(fp); uint32_t n=(uint32_t)((len-skip)/(4*cfg.lanes));
        const int16_t*iq=(const int16_t*)(buf+skip); int ch=chunk?chunk:1024; int ph8=getenv("FPV_PH8")!=0; if(ph8){ n=(uint32_t)(len-skip); if(getenv("FPV_N")&&(uint32_t)atoi(getenv("FPV_N"))<n) n=(uint32_t)atoi(getenv("FPV_N")); }
        uint32_t hole_at=0,hole_n=0; if(getenv("FPV_HOLE")) sscanf(getenv("FPV_HOLE"),"%u,%u",&hole_at,&hole_n);   /* both multiples of the chunk */
        if(getenv("FPV_PIX")) pixfp=fopen(getenv("FPV_PIX"),"wb");
        if(getenv("FPV_SF")) sffp=fopen(getenv("FPV_SF"),"wb"); sf_sat=getenv("FPV_SAT")?(float)atof(getenv("FPV_SAT")):(cfg.color?1.0f:0.0f);
        double t0=now();
        for(int r=0;r<reps;r++){ memset(&S,0,sizeof S); fpv_sfield_init(&sfl); sf_rows=sf_fields=sf_full=sf_ok=0; dec.cb=stream_cb; fpv_reset(&dec); pthread_t t1,t2; if(g_async==2){ pthread_create(&t1,0,th_chroma,0); pthread_create(&t2,0,th_rows,0); } for(uint32_t o=0;o<n;o+=ch){ uint32_t m=n-o<(uint32_t)ch?n-o:(uint32_t)ch; if(hole_n && o>=hole_at && o<hole_at+hole_n){ if(o==hole_at) fpv_skip(&dec,hole_n); continue; } if(hole_n && o<hole_at && o+m>hole_at) m=hole_at-o; if(getenv("FPV_GAP")&&getenv("FPV_F8H")){ int gn=0,gk=0,gm=0; sscanf(getenv("FPV_GAP"),"%d,%d,%d",&gn,&gk,&gm); uint32_t rec=o/65536u; if(gn>0&&rec>=(uint32_t)gn&&((rec-gn)%(uint32_t)(gn))<(uint32_t)gk){ if(((rec-gn)%(uint32_t)gn)==0){ if(gm) fpv_reset(&dec); else fpv_rec_gap(&dec); } continue; } } if(ph8&&getenv("FPV_F8H")) fpv_feed_f8rec(&dec,buf+skip+o,m); else if(ph8) fpv_feed_ph8(&dec,(const int8_t*)buf+skip+o,m); else fpv_feed(&dec,iq+(size_t)o*2*cfg.lanes,m); if(g_async==1){ fpv_chroma_poll(&dec); rq_drain(0); } } fpv_flush(&dec); if(g_async==1){ fpv_chroma_poll(&dec); rq_drain(1); } if(g_async==2){ while(dec.cq_rd!=dec.cq_wr) usleep(100); usleep(2000); g_stop=1; pthread_join(t1,0); pthread_join(t2,0); rq_drain(1); g_stop=0; } }
        if(g_nzlog) printf("nz mean var by filter: 3.0 %.5f (%ld)  2.6 %.5f (%ld)  1.5 %.5f (%ld)\n",nz_n[0]?nz_sum[0]/nz_n[0]:0,nz_n[0],nz_n[1]?nz_sum[1]/nz_n[1]:0,nz_n[1],nz_n[2]?nz_sum[2]/nz_n[2]:0,nz_n[2]);
        if(pixfp) fclose(pixfp);
        if(sffp) fclose(sffp);
        if(getenv("FPV_SFUV")){ int m=fpv_sfield_flush(&sfl); FILE*f2=fopen(getenv("FPV_SFUV"),"wb"); static float z[FPV_CW];
            for(int r=24;r<24+m&&r<FPV_NFMAX;r++){ int c=sfl.fld.nc[r]; fwrite(c?sfl.fld.fu+r*FPV_CW:z,4,FPV_CW,f2); fwrite(c?sfl.fld.fv+r*FPV_CW:z,4,FPV_CW,f2); fwrite(c?sfl.fld.fx+r*FPV_CW:z,4,FPV_CW,f2);} fclose(f2); printf("flushed %d rows\n",m); }
        printf("fields: %ld  rows placed: %ld (%.1f per field, %.1f %% of the rows of the signal)  fields with >= 280 new rows: %ld  rows lost before a V-sync: %u\n",sf_fields,sf_rows,sf_fields?(double)sf_rows/sf_fields:0.0,100.0*sf_rows/(n/983.04),sf_full,sfl.rows_lost);
        if(g_async) printf("async=%d rows with no colour in time: %ld  queue drops: %u\n",g_async,g_nocol,dec.cq_drop);
        if(cfg.color) printf("colour: fields with lock %ld of %ld  rows with colour %u  drift %.0f Hz  burst %.3f MHz  q %.2f\n",sf_ok,sf_fields,sfl.c_rows,sfl.c_fd,sfl.c_amp,sfl.c_q);
        double dt=(now()-t0)/reps;
#ifdef FPV_PROF
        { extern double fpv_prof[8]; static const char*nm[8]={"convert","halfband","postfir","lb_append","track+cb","cb","chroma","-"};
          for(int i=0;i<7;i++) printf("prof %-10s %7.2f ns/sample\n",nm[i],fpv_prof[i]/n/reps); }
#endif
        printf("stream: %u steps (%.1f ms of signal) decoded in %.2f ms = %.2f ns/sample; rows=%ld good=%ld low/mid/high=%ld/%ld/%ld vsyncs=%ld lines per field=%.2f L=%.3f\n",n,n/15360.0,dt,dt*1e6/n,S.rows,S.good,S.st[0],S.st[1],S.st[2],S.vs,S.nfn?(double)S.nfsum/S.nfn:0.0,dec.L*2);
        if(rowfp) fclose(rowfp);
        return 0; }
    for(int a=2;a<argc;a++){
        FILE*fp=fopen(argv[a],"rb"); if(!fp){perror(argv[a]);continue;}
        size_t len=fread(buf,1,sizeof buf,fp); fclose(fp);
        const char*nm=strrchr(argv[a],'/'); nm=nm?nm+1:argv[a]; char name[256]; snprintf(name,sizeof name,"%s",nm);
        char*dot=strrchr(name,'.'); if(dot)*dot=0;
        if(len<=skip) continue;
        uint32_t n=(uint32_t)((len-skip)/(4*cfg.lanes)); const int16_t*iq=(const int16_t*)(buf+skip);
        int ph8=getenv("FPV_PH8")!=0; if(ph8) n=(uint32_t)(len-skip);
        double t0=now();
        for(int r=0;r<reps;r++){
            if(ph8){ int ch=chunk?chunk:4096; cap.n=0;cap.vs_idx=-1000;cap.n_good=0; dec.cb=chunk_cb; dec.user=&cap; fpv_reset(&dec);
                   for(uint32_t o=0;o<n;o+=ch) fpv_feed_ph8(&dec,(const int8_t*)buf+skip+o,n-o<(uint32_t)ch?n-o:(uint32_t)ch);
                   fpv_flush(&dec); cap.is_pal=dec.is_pal; cap.L=(float)dec.L; cap.blank=dec.blank; cap.use_freq=dec.use_freq; cap.rms=0; cap.ratio=0; cap.state=dec.state; cap.vs_score=0; fpv_color_fit(&dec,&cap); }
            else if(!chunk) fpv_decode_capture(&dec,iq,n,&cap);
            else { cap.n=0;cap.vs_idx=-1000;cap.n_good=0; dec.cb=chunk_cb; dec.user=&cap; fpv_reset(&dec);
                   for(uint32_t o=0;o<n;o+=chunk) fpv_feed(&dec,iq+(size_t)o*2*cfg.lanes,n-o<(uint32_t)chunk?n-o:(uint32_t)chunk);
                   fpv_flush(&dec); cap.is_pal=dec.is_pal; cap.L=(float)dec.L; cap.blank=dec.blank; cap.use_freq=dec.use_freq; cap.rms=0; cap.ratio=0; cap.state=dec.state; cap.vs_score=0; fpv_color_fit(&dec,&cap); }
        }
        double dt=(now()-t0)/reps; tsum+=dt; nt++; if(dt>tmax)tmax=dt; nsamp+=n;
        if(!quiet) printf("%s %s sync=%s side=%d L=%.3f rows=%d good=%d vs=%d(%.2f) blank=%.2f rms=%.1f ratio=%.3f st=%d  %.2f ms %.1f ns/smp\n",
            name,cap.is_pal?"PAL":"NTSC",cap.use_freq?"freq":"amp",dec.side,cap.L*2,cap.n,cap.n_good,cap.vs_idx,cap.vs_score,cap.blank,cap.rms,cap.ratio,cap.state,dt,dt*1e6/n);
        snprintf(path,sizeof path,"%s_%s.f32",argv[1],name); fp=fopen(path,"wb");
        for(int r=0;r<cap.n;r++) fwrite(cap.rows[r].pix,4,FPV_W,fp); fclose(fp);
        snprintf(path,sizeof path,"%s_%s.meta",argv[1],name); fp=fopen(path,"w");
        fprintf(fp,"%d %d %d %.3f %.4f %d\n",cap.n,cap.vs_idx,cap.state,cap.rms,cap.ratio,cap.is_pal);
        for(int r=0;r<cap.n;r++) fprintf(fp,"%d %d %d %d %.4g %.2f %.3f %.3f\n",cap.rows[r].frow,cap.rows[r].good,cap.rows[r].vsync,cap.rows[r].state,cap.rows[r].amp,cap.rows[r].q,cap.rows[r].gone,cap.rows[r].blank);
        fclose(fp);
        if(cfg.color){
            if(!quiet) printf("   colour: %s q=%.2f drift=%.0f Hz amp=%.3f MHz burst lines normal/inverted=%d/%d s=%d\n",cap.c_ok?"LOCK":"no lock",cap.c_q,cap.c_fd,cap.c_amp,cap.c_norm,cap.c_inv,cap.c_s);
            if(getenv("FPV_DBG")){ for(int r=0;r<cap.n;r+=6) printf("     row %3d bump %+.2f bw %+d |b| %.3f blank %.2f\n",r,cap.rows[r].bump,cap.rows[r].bw,sqrtf(cap.rows[r].br*cap.rows[r].br+cap.rows[r].bi*cap.rows[r].bi),cap.rows[r].blank); }
            static float u[FPV_CW],v[FPV_CW],z[FPV_CW]; snprintf(path,sizeof path,"%s_%s.uv",argv[1],name); fp=fopen(path,"wb");
            for(int r=0;r<cap.n;r++){ float g=cap.c_amp>0?(1.16f*0.15f/0.7f)/cap.c_amp:0; if(!fpv_color_row(&cap,r,u,v)){memset(u,0,sizeof u);memset(v,0,sizeof v);} for(int i=0;i<FPV_CW;i++) z[i]=g*g*cap.rows[r].cx[i]; fwrite(u,4,FPV_CW,fp);fwrite(v,4,FPV_CW,fp);fwrite(z,4,FPV_CW,fp);} fclose(fp); }
        int w=fpv_field_add(&fld,&cap,persist);
        if(!quiet){ if(!w) printf("   left out (corr=%.2f off=%d)\n",fld.last_corr,fld.last_off); else printf("   wrote %d rows\n",w); }
    }
    int filled=0; for(int r=0;r<fld.nf;r++) filled+=fld.have[r];
    float hi=fpv_field_white(&fld);
    printf("field rows filled: %d / %d  hi=%.3f   decode avg %.3f ms max %.3f ms   %.2f ns/sample\n",filled,fld.nf,hi,tsum/(nt?nt:1),tmax,tsum*1e6/(nsamp?nsamp:1));
    snprintf(path,sizeof path,"%s_field.f32",argv[1]); FILE*fp=fopen(path,"wb"); fwrite(fld.f,4,(size_t)fld.nf*FPV_W,fp); fclose(fp);
    int rows=fpv_field_gray(&fld,gray,-0.2f,hi);
    snprintf(path,sizeof path,"%s_field.pgm",argv[1]); fp=fopen(path,"wb"); fprintf(fp,"P5\n%d %d\n255\n",FPV_W,rows); fwrite(gray,1,(size_t)rows*FPV_W,fp); fclose(fp);
    float sat=getenv("FPV_SAT")?(float)atof(getenv("FPV_SAT")):(cfg.color?1.0f:0.0f);
    double t0=now(); for(int i=0;i<50;i++) fpv_field_blit_color(&fld,canvas,640,360,640,-0.2f,hi,1,sat); double tb=(now()-t0)/50;
    snprintf(path,sizeof path,"%s_canvas43.ppm",argv[1]); fp=fopen(path,"wb"); fprintf(fp,"P6\n640 360\n255\n");
    for(int i=0;i<640*360;i++){fputc((canvas[i]>>16)&255,fp);fputc((canvas[i]>>8)&255,fp);fputc(canvas[i]&255,fp);} fclose(fp);
    printf("blit %.3f ms\n",tb);
    return 0;
}
