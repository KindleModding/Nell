package org.k1.launcher;

import java.awt.Color;
import java.awt.Font;
import java.awt.Graphics;
import java.awt.event.KeyEvent;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.PrintStream;
import java.net.Socket;
import java.util.ArrayList;
import java.util.Arrays;

import com.amazon.ebook.framework.gui.event.p;
import com.amazon.ebook.framework.gui.event.q;
import com.amazon.ebook.framework.gui.n;

/**
 * Homebrew launcher for the Kindle 1 (firmware 1.2), as a booklet.
 * Lists the folders in /mnt/us/homebrew that contain a start.sh; picking one asks
 * the stock execserver to run launch.sh, which pauses this interface meanwhile.
 *
 * The one- and two-letter names are Amazon's obfuscated API; see ../README.md.
 * Java 1.4 only: no StringBuilder (so no "+" on strings), no generics, no for-each.
 */
public class Launcher extends com.amazon.ebook.framework.d
        implements com.amazon.ebook.framework.gui.event.b {

    static final String DIR = "/mnt/us/homebrew";
    /** One byte per startup that has not reached Home yet. At 3 the launcher stays out of the way. */
    static final String STARTS = "/opt/amazon/ebook/homebrew-starts";
    static final int EXEC_PORT = 10699;
    static final int OPEN = 1069;               // our own message number; Amazon's go up to 80
    static final int MAX = 10, TOP = 90, ROW = 60;

    String[] apps = new String[0];
    String status = null;
    boolean running = false;
    int first = 0;                              // where the wheel starts: the last program used

    public Launcher() { super(); }

    public String getName() { return "Homebrew"; }

    /** Init, once at startup. Never let an error out into the framework. */
    public void C() {
        try {
            super.C();
            if (new File(STARTS).length() >= 3) {
                log("turned off: the last 3 startups did not finish; install again to turn on", null);
                return;
            }
            FileOutputStream starts = new FileOutputStream(STARTS, true);
            starts.write('.');
            starts.close();
            com.amazon.ebook.framework.a me = this;
            p events = p.a();
            events.a(me, (com.amazon.ebook.framework.gui.event.b) this);
            events.a(me, (com.amazon.ebook.framework.gui.event.a) this);
            events.a(me, (com.amazon.ebook.framework.gui.d) this);
            log("launcher loaded, waiting for Home", null);
            Thread t = new Thread(new AddEntry());
            t.setDaemon(true);
            t.start();
        } catch (Throwable t) { log("could not start", t); }
    }

    /** Writes what happened at startup where it can be read over USB. */
    static void log(String what, Throwable t) {
        System.out.println("K1Launcher: ".concat(what));
        if (t != null) t.printStackTrace();
        try {
            PrintStream out = new PrintStream(new FileOutputStream(DIR.concat("/launcher.log")));
            out.println(what);
            if (t != null) t.printStackTrace(out);
            out.close();
        } catch (Throwable e) { }
    }

    /** Adds the menu entry as soon as Home has started, which may be after us. */
    static class AddEntry implements Runnable {
        public void run() {
            try {
                for (int i = 0; i < 300; i++) {
                    if (com.amazon.ebook.booklet.home.HomeMenu.install("Homebrew", OPEN)) {
                        new File(STARTS).delete();
                        log("menu entry added", null);
                        return;
                    }
                    Thread.sleep(1000);
                }
                log("Home did not start, no menu entry", null);
            } catch (Throwable t) {
                log("no menu entry", t);
            }
        }
    }

    /** Opened. */
    public void c() {
        super.c();
        if (!running) status = null;
        scan();
    }

    public int[] D() { return new int[] { OPEN }; }
    public void a(q message) { }        // the framework has already switched to us

    void scan() {
        String[] names = new File(DIR).list();
        ArrayList found = new ArrayList();
        if (names != null) {
            Arrays.sort(names);
            for (int i = 0; i < names.length && found.size() < MAX; i++)
                if (safe(names[i]) && new File(new File(DIR, names[i]), "start.sh").isFile())
                    found.add(names[i]);
        }
        if (first >= found.size()) first = 0;
        apps = (String[]) found.toArray(new String[found.size()]);
    }

    /** Names go on a shell command line, so allow only harmless characters. */
    static boolean safe(String s) {
        if (s.length() == 0 || s.length() > 40 || s.charAt(0) == '.' || s.charAt(0) == '-') return false;
        for (int i = 0; i < s.length(); i++) {
            char ch = s.charAt(i);
            if (!(ch >= 'a' && ch <= 'z' || ch >= 'A' && ch <= 'Z' || ch >= '0' && ch <= '9'
                    || ch == ' ' || ch == '-' || ch == '_' || ch == '.')) return false;
        }
        return true;
    }

    /** What the scroll wheel can select. */
    public n[] a() {
        ArrayList items = new ArrayList();
        for (int i = 0; i < apps.length; i++)
            items.add(new n(60, TOP + i * ROW, 480, ROW - 20, i == first, new Pick(this, i)));
        try {
            n menu = (n) menuButton();
            menu.a(apps.length == 0);   // "start here" flag
            items.add(menu);
        }
        catch (Throwable t) { t.printStackTrace(); }
        return (n[]) items.toArray(new n[items.size()]);
    }

    /**
     * The Menu button at the bottom: gui.a.b.a().a(this, b), where b is our popup menu.
     * By reflection because source code can't name gui.a.b: gui.a is also an interface.
     */
    Object menuButton() throws Exception {
        String base = "com.amazon.ebook.framework.";
        Class maker = Class.forName(base.concat("gui.a.b"));
        Class[] types = { Class.forName(base.concat("a")), Class.forName(base.concat("gui.k")) };
        Object it = maker.getMethod("a", new Class[0]).invoke(null, new Object[0]);
        return maker.getMethod("a", types).invoke(it, new Object[] { this, b });
    }

    public void a(com.amazon.ebook.framework.gui.q screen, Graphics g) {
        super.a(screen, g);
        a(screen, g, "Homebrew");
        g.setColor(Color.black);
        g.setFont(new Font("SansSerif", Font.BOLD, 24));
        for (int i = 0; i < apps.length; i++) {
            int y = TOP + i * ROW;
            g.drawString(String.valueOf((i + 1) % 10), 40, y + 28);
            g.drawString(apps[i], 80, y + 28);
            g.drawLine(40, y + 40, 575, y + 40);
        }
        g.setFont(new Font("SansSerif", Font.PLAIN, 20));
        String s = status;
        if (s == null) s = apps.length == 0 ? "No programs found in the homebrew folder."
                                            : "Use the wheel, or press a number.";
        g.drawString(s, 40, 730);
    }

    public void keyTyped(KeyEvent e) {
        int i = "1234567890".indexOf(e.getKeyChar());
        if (i >= 0 && i < apps.length) start(i);
        else super.keyTyped(e);
    }

    void start(int i) {
        synchronized (this) {
            if (running || i >= apps.length) return;
            running = true;
            first = i;
        }
        status = "Starting ".concat(apps[i]).concat("...");
        redraw();
        Thread t = new Thread(new Run(this, apps[i]));
        t.setDaemon(true);
        t.start();
    }

    void redraw() {
        try { com.amazon.ebook.framework.b.a().B().repaint(); }
        catch (Throwable t) { t.printStackTrace(); }
    }

    static class Pick implements com.amazon.ebook.framework.gui.c {
        final Launcher owner; final int index;
        Pick(Launcher owner, int index) { this.owner = owner; this.index = index; }
        public void a(int unused) { owner.start(index); }
    }

    /** Runs one program and waits for it. Most of the wait is spent paused. */
    static class Run implements Runnable {
        final Launcher owner; final String app;
        Run(Launcher owner, String app) { this.owner = owner; this.app = app; }

        public void run() {
            String result;
            try {
                Socket s = new Socket("127.0.0.1", EXEC_PORT);
                byte[] buf = new byte[16];
                int len;
                try {
                    String cmd = "exec sh ".concat(DIR).concat("/launch.sh '").concat(app).concat("'\0");
                    s.getOutputStream().write(cmd.getBytes());
                    InputStream in = s.getInputStream();
                    len = in.read(buf);
                } finally { s.close(); }
                String code = len > 0 ? new String(buf, 0, len).trim() : "no reply";
                result = code.equals("0") ? null
                        : app.concat(" stopped with an error (").concat(code).concat(").");
            } catch (Throwable t) {
                result = "Could not start: ".concat(String.valueOf(t.getMessage()));
            }
            owner.status = result;
            owner.running = false;
            owner.redraw();
        }
    }
}
