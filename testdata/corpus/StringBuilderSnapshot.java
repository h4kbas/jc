public class StringBuilderSnapshot {
    public static void main(String[] args) {
        StringBuilder sb = new StringBuilder();
        sb.append("name");
        String first = sb.toString();
        sb.setLength(0);
        sb.append("nums");
        String second = sb.toString();
        sb.append("-suffix");
        String third = sb.toString();

        StringBuffer buf = new StringBuffer("left");
        String before = buf.toString();
        buf.delete(0, buf.length());
        buf.append("right");
        String after = buf.toString();

        System.out.println(first + "," + second + "," + third);
        System.out.println(before + "," + after);
        System.out.println(first.equals("name") + ":" + second.equals("nums") + ":" + before.equals("left"));
    }
}
