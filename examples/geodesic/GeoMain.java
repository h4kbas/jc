import net.sf.geographiclib.Geodesic;
import net.sf.geographiclib.GeodesicData;
import net.sf.geographiclib.GeodesicLine;
import net.sf.geographiclib.PolygonArea;
import net.sf.geographiclib.PolygonResult;

public class GeoMain {
    public static void main(String[] args) {
        Geodesic g = Geodesic.WGS84;
        GeodesicData d = g.Inverse(40.6, -73.8, 51.6, -0.5);
        System.out.println("s12=" + d.s12 + " azi1=" + d.azi1 + " azi2=" + d.azi2);
        GeodesicLine line = g.Line(40.6, -73.8, 51.6);
        GeodesicData p = line.Position(1000000.0);
        System.out.println("lat2=" + p.lat2 + " lon2=" + p.lon2);
        PolygonArea poly = new PolygonArea(g, false);
        poly.AddPoint(40.6, -73.8);
        poly.AddPoint(51.6, -0.5);
        poly.AddPoint(48.8, 2.3);
        PolygonResult r = poly.Compute(false, true);
        System.out.println("perimeter=" + r.perimeter + " area=" + r.area);
    }
}
