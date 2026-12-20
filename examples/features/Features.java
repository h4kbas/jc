interface Animal { String sound(); }

class Dog implements Animal {
    static int count;
    final String name;
    Dog(String n) { name = n; count++; }
    public String sound() { return name + " says woof"; }
    public String toString() { return "Dog(" + name + ")"; }
    public boolean equals(Object o) { return o instanceof Dog && ((Dog) o).name.equals(name); }
    public int hashCode() { return name.hashCode(); }
}

class Cat implements Animal {
    public String sound() { return "meow"; }
}

public class Features {
    static int counter = 40;
    static final String GREETING = "hi";
    static final int ANSWER = 42;
    long big = 1L << 40;
    double ratio = 1.5;

    static int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }

    public static void main(String[] args) {
        System.out.println(GREETING + " answer=" + ANSWER + " counter=" + counter);
        counter += 2;
        System.out.println("counter=" + counter);
        Animal[] zoo = new Animal[3];
        zoo[0] = new Dog("rex");
        zoo[1] = new Cat();
        zoo[2] = new Dog("fido");
        for (Admin a : new Admin[0]) {}
        for (Animal a : zoo) System.out.println(a.sound());
        System.out.println("dogs=" + Dog.count);
        Dog d1 = new Dog("rex");
        Dog d2 = new Dog("rex");
        System.out.println("equals=" + d1.equals(d2) + " hash=" + (d1.hashCode() == d2.hashCode()));
        System.out.println("instanceof=" + (zoo[1] instanceof Animal) + " " + (zoo[1] instanceof Dog));
        System.out.println("fact=" + fact(6));
        Features f = new Features();
        System.out.println("big=" + f.big + " ratio=" + f.ratio);
        System.out.println("div=" + (7 / 2) + " rem=" + (7 % 2) + " neg=" + (-7 / 2));
        System.out.println("shifts=" + (1 << 10) + " " + (-16 >> 2) + " " + sizeof());
        System.out.println("cast=" + ((long) f.ratio) + " " + (int) f.ratio);
        int[] nums = new int[4];
        for (int i = 0; i < nums.length; i++) nums[i] = i * i;
        int sum = 0;
        for (int n : nums) sum += n;
        System.out.println("sum=" + sum);
        String[][] grid = new String[2][3];
        grid[1][2] = "x";
        System.out.println("grid=" + grid[1][2] + " len=" + grid.length + "," + grid[0].length);
        try {
            Object o = "text";
            Integer bad = (Integer) o;
            System.out.println("no cce " + bad);
        } catch (ClassCastException e) {
            System.out.println("cce ok");
        }
        try {
            int[] a = null;
            System.out.println(a[0]);
        } catch (NullPointerException e) {
            System.out.println("npe ok");
        }
        try {
            int[] a = new int[2];
            a[5] = 1;
        } catch (ArrayIndexOutOfBoundsException e) {
            System.out.println("aioobe ok");
        }
        System.out.println("switch=" + describe(3) + describe(9));
        System.out.println(String.valueOf(123) + " " + Integer.toString(77));
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 3; i++) sb.append(i).append(',');
        System.out.println(sb.toString());
        System.out.println("sqrt=" + Math.sqrt(9));
        System.out.println("min/max=" + Math.min(3, 9) + Math.max(3L, 9L) + Math.abs(-5));
        System.out.println("time=" + (System.currentTimeMillis() > 0));
        if (args.length == 0) System.out.println("no args");
        System.out.println("char=" + (char) ('a' + 1) + " " + Character.toString('z'));
        System.out.println("ternary=" + (sum > 10 ? "big" : "small"));
    }

    static int sizeof() { return 4; }

    static String describe(int n) {
        switch (n) {
            case 1: return "one";
            case 2: return "two";
            case 3: return "three";
            default: return "many";
        }
    }
}

class Admin implements Animal {
    public String sound() { return "admin"; }
}
