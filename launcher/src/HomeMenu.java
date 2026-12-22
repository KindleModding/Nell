package com.amazon.ebook.booklet.home;

import java.lang.reflect.Field;
import java.util.ArrayList;

import com.amazon.ebook.framework.gui.b;
import com.amazon.ebook.framework.gui.event.p;
import com.amazon.ebook.framework.gui.kc;

/**
 * Home's own menu plus one entry, which sends a message to the launcher.
 * In Amazon's package because the menu class (w) is not public; Amazon's x extends w the
 * same way. Home builds the entries anew, with b(), each time the menu opens.
 * Nothing of Amazon's is changed on disk.
 * Don't write "x.class": Java 1.4 can't load what today's compiler makes of it.
 */
public class HomeMenu extends w {
    private final String label;
    private final int message;

    private HomeMenu(fb home, String label, int message) {
        super(home);
        this.label = label;
        this.message = message;
    }

    protected ArrayList b() {
        ArrayList entries = super.b();
        try { entries.add(new kc(label, true, new Click(A, message))); }
        catch (Throwable t) { t.printStackTrace(); }    // the stock menu still works
        return entries;
    }

    /** Puts the entry in. False if Home has not started yet; throws if this Home is different. */
    public static boolean install(String label, int message) throws Exception {
        Object view = get("q", "E", null);          // q.E: Home's list view
        if (view == null) return false;
        fb home = (fb) get("l", "o", view);         // l.o: Home itself
        if (home == null) return false;
        Object menu = get("fb", "m", home);         // fb.m: its menu
        if (menu == null) return false;
        if (menu instanceof HomeMenu) return true;
        if (menu.getClass() != type("w")) throw new Exception("unexpected menu class");
        HomeMenu mine = new HomeMenu(home, label, message);
        field("fb", "m").set(home, mine);
        return true;
    }

    private static Class type(String name) throws Exception {
        return Class.forName("com.amazon.ebook.booklet.home.".concat(name));
    }
    private static Field field(String type, String name) throws Exception {
        Field f = type(type).getDeclaredField(name);
        f.setAccessible(true);
        return f;
    }
    private static Object get(String type, String name, Object o) throws Exception { return field(type, name).get(o); }

    private static class Click implements b {
        final int message;
        final fb home;
        Click(fb home, int message) { this.home = home; this.message = message; }
        public void a(kc entry) {
            try { kc.D.b().a(kc.D); }                     // what the "Close" entry does
            catch (Throwable t) { t.printStackTrace(); }
            try { p.a().a(home, p.a().a(message, null, true)); }    // from Home; true = open the receiver
            catch (Throwable t) { t.printStackTrace(); }
        }
    }
}
