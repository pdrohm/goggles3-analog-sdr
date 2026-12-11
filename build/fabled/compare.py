import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
from PIL import Image
out='resultados/passo7_fable/c_port/'; R='resultados/passo7_iq/r4m/'
for nm in ['p0c_1','p0c_5','p04_1','p08_2','p0c_3']:
    o=P.decode(R+nm+'.iq',verbose=False); img,blank=P.active(o)
    c=np.fromfile(out+'c_'+nm+'.f32','<f4').reshape(-1,768)
    d=c-img; print(nm,'shape',c.shape,img.shape,'corr=%.6f rms_diff=%.4f MHz max=%.3f  img_std=%.3f'%(np.corrcoef(c.ravel(),img.ravel())[0,1],d.std(),abs(d).max(),img.std()))
# field: python composite PNG vs C
py=np.asarray(Image.open(out+'py_field.png')).astype(float)
cf=np.asarray(Image.open(out+'c_field.pgm')); Image.fromarray(cf).resize((768,576),Image.BICUBIC).save(out+'c_field.png')
cc=np.asarray(Image.open(out+'c_field.png')).astype(float)
print('field png',py.shape,cc.shape,'corr=%.4f  mean abs diff=%.2f/255'%(np.corrcoef(py.ravel(),cc.ravel())[0,1],abs(py-cc).mean()))
ref=np.asarray(Image.open('resultados/passo7_fable/r4m_field.png')).astype(float)
print('vs r4m_field.png',ref.shape,'corr=%.4f mean abs diff=%.2f/255'%(np.corrcoef(ref.ravel(),cc.ravel())[0,1],abs(ref-cc).mean()))
for n in ['c_canvas','c_canvas43']: Image.open(out+n+'.ppm').save(out+n+'.png')
