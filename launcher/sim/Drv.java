import java.awt.*;import java.awt.event.*;import java.awt.image.*;import java.io.*;
/** Starts the framework, then plays a script: numbers = key codes, "NAME.png" = screenshot, "wN" = wait N ms, "k1" = be a Kindle 1 for the update check (no serial number here), "scan" = find codes that change the screen */
public class Drv {
 static Robot r; static Frame f;
 static BufferedImage shot(){ return r.createScreenCapture(new Rectangle(0,0,600,800)); }
 static int diff(BufferedImage a,BufferedImage b){int n=0;for(int y=0;y<760;y++)for(int x=0;x<600;x++)if(a.getRGB(x,y)!=b.getRGB(x,y))n++;return n;}
 static void key(int code,int ch,int mod){ Component c=KeyboardFocusManager.getCurrentKeyboardFocusManager().getFocusOwner(); if(c==null)c=f; EventQueue q=Toolkit.getDefaultToolkit().getSystemEventQueue(); long t=System.currentTimeMillis();
  q.postEvent(new KeyEvent(c,KeyEvent.KEY_PRESSED,t,mod,code,(char)ch)); if(ch!=65535)q.postEvent(new KeyEvent(c,KeyEvent.KEY_TYPED,t,mod,0,(char)ch)); q.postEvent(new KeyEvent(c,KeyEvent.KEY_RELEASED,t,mod,code,(char)ch)); }
 public static void main(final String[] a) throws Exception {
  Thread t=new Thread(){public void run(){try{ r=new Robot(); Thread.sleep(6500); for(Frame x:Frame.getFrames()){System.out.println("DRV frame "+x+" "+x.isShowing()); if(x.isShowing())f=x;}
   Component fo=KeyboardFocusManager.getCurrentKeyboardFocusManager().getFocusOwner(); System.out.println("DRV focus "+fo);
   String out=System.getProperty("drv.out");
   for(String s:System.getProperty("drv.script").split(",")){
    if(s.endsWith(".png")) javax.imageio.ImageIO.write(shot(),"png",new File(out,s));
    else if(s.equals("k1")){ for(java.lang.reflect.Field x:Class.forName("com.amazon.ebook.framework.impl.k").getDeclaredFields()) if(x.getName().equals("C")&&x.getType()==short.class){ x.setAccessible(true); x.setShort(null,(short)1); } }
    else if(s.startsWith("w")) Thread.sleep(Integer.parseInt(s.substring(1)));
    else if(s.startsWith("ask:")){ try{ Object o=null; Class c=Class.forName(s.substring(4)); java.lang.reflect.Constructor k=c.getDeclaredConstructor(); k.setAccessible(true); o=k.newInstance(); Object n=null; for(java.lang.reflect.Method m:c.getMethods()) if(m.getParameterCount()==0&&(m.getName().equals("A")||m.getName().equals("a")||m.getName().equals("D")||m.getName().equals("getName"))){ m.setAccessible(true); Object v; try{v=m.invoke(o);}catch(Throwable e){v=e.getCause();} String t=String.valueOf(v); if(v instanceof Object[])t=java.util.Arrays.toString((Object[])v); if(v instanceof int[])t=java.util.Arrays.toString((int[])v); System.out.println("DRV ask "+s.substring(4)+"."+m.getName()+" = "+t); } }catch(Throwable e){System.out.println("DRV ask "+s+" "+e);} }
    else if(s.startsWith("scan")){ String[] p=s.split(":"); for(int c=Integer.parseInt(p[1]);c<Integer.parseInt(p[2]);c++){ BufferedImage b=shot(); key(c,65535,0); Thread.sleep(90); int d=diff(b,shot()); if(d>0) System.out.println("DRV code "+c+" changed "+d); } }
    else { String[] p=s.split("/"); key(Integer.parseInt(p[0]),p.length>1?Integer.parseInt(p[1]):65535,p.length>2?Integer.parseInt(p[2]):0); Thread.sleep(500);} }
   System.out.println("DRV done"); Runtime.getRuntime().halt(0);
  }catch(Throwable e){e.printStackTrace();Runtime.getRuntime().halt(1);}}}; t.start();
  Class.forName("com.amazon.ebook.framework.Main").getMethod("main",String[].class).invoke(null,(Object)new String[0]); } }
