// release: 17
public class SealedPatterns {
    sealed interface Shape permits Circle, Square, Rect {
        double area();
    }

    static final class Circle implements Shape {
        final double r;
        Circle(double r) { this.r = r; }
        public double area() { return 3.0 * r * r; }
    }

    static final class Square implements Shape {
        final double s;
        Square(double s) { this.s = s; }
        public double area() { return s * s; }
    }

    static final class Rect implements Shape {
        final double w, h;
        Rect(double w, double h) { this.w = w; this.h = h; }
        public double area() { return w * h; }
    }

    sealed abstract static class Animal permits Dog, Cat {}
    static final class Dog extends Animal {}
    static final class Cat extends Animal {}

    static double area(Shape s) {
        if (s instanceof Circle c) return 3.0 * c.r * c.r;
        if (s instanceof Square q) return q.s * q.s;
        if (s instanceof Rect r) return r.w * r.h;
        return 0;
    }

    static String describe(Shape s) {
        String out = "unknown";
        if (s instanceof Circle c && c.r > 2) {
            out = "big circle " + c.r;
        } else if (s instanceof Circle c) {
            out = "circle " + c.r;
        } else if (s instanceof Square q) {
            out = "square " + q.s;
        } else if (s instanceof Rect r) {
            out = "rect " + r.w + "x" + r.h;
        }
        return out;
    }

    static String kind(Animal a) {
        if (a instanceof Dog) return "dog";
        if (a instanceof Cat) return "cat";
        return "animal";
    }

    static boolean hasPermitted(Class<?> cls, String name) {
        Class<?>[] permitted = cls.getPermittedSubclasses();
        if (permitted == null) return false;
        for (Class<?> c : permitted) {
            if (c.getSimpleName().equals(name)) return true;
        }
        return false;
    }

    public static void main(String[] args) {
        Shape[] shapes = {
            new Circle(3), new Circle(1), new Square(4), new Rect(2, 5)
        };
        for (Shape s : shapes) {
            System.out.println(describe(s) + " area=" + area(s));
        }
        Object o = new Circle(2);
        System.out.println((o instanceof Circle c ? c.r : -1) + " " + (o instanceof Square));
        System.out.println(!(o instanceof Square) && o instanceof Shape);
        System.out.println(kind(new Dog()) + " " + kind(new Cat()));
        System.out.println(Shape.class.isSealed() + " " + Animal.class.isSealed()
                + " " + Circle.class.isSealed());
        System.out.println(Circle.class.getPermittedSubclasses() == null);
        System.out.println(hasPermitted(Shape.class, "Circle") + " "
                + hasPermitted(Shape.class, "Square") + " "
                + hasPermitted(Shape.class, "Rect") + " "
                + hasPermitted(Animal.class, "Dog") + " "
                + hasPermitted(Animal.class, "Cat") + " "
                + hasPermitted(Shape.class, "Dog"));
    }
}
