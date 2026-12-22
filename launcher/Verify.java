/** Verify CLASS... - load each class with the JVM's bytecode verifier on; fail if any is refused. */
public class Verify {
    public static void main(String[] names) {
        int bad = 0;
        for (String n : names)
            try { Class.forName(n, true, Verify.class.getClassLoader()); }
            catch (Throwable t) { bad++; System.err.println("FAIL: Java refuses " + n + ": " + t); }
        System.out.println("verify: " + (names.length - bad) + " of " + names.length + " classes accepted");
        if (bad > 0 || names.length == 0) System.exit(1);
    }
}
