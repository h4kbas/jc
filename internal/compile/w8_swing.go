package compile

import "fmt"

// W8 Swing components layered on top of the AWT peers/event loop and Java2D
// pipeline. Runtime implementation: runtime/jc_awt.c (jc_swing_impl.h).

var swingReq = append(append([]string{}, awtReq...),
	"[Ljava/awt/event/ActionListener;",
	"[Ljava/awt/event/AdjustmentListener;",
	"[Ljava/awt/event/ItemListener;",
	"[Ljavax/swing/event/ChangeListener;",
	"[Ljavax/swing/event/ListSelectionListener;",
	"javax/swing/AbstractAction",
	"javax/swing/AbstractButton",
	"javax/swing/Action",
	"javax/swing/ActionMap",
	"javax/swing/Box",
	"javax/swing/Box$Filler",
	"javax/swing/BoundedRangeModel",
	"javax/swing/ButtonGroup",
	"javax/swing/ButtonModel",
	"javax/swing/ComboBoxModel",
	"javax/swing/DefaultButtonModel",
	"javax/swing/DefaultComboBoxModel",
	"javax/swing/DefaultListModel",
	"javax/swing/Icon",
	"javax/swing/ImageIcon",
	"javax/swing/InputMap",
	"javax/swing/JButton",
	"javax/swing/JCheckBox",
	"javax/swing/JCheckBoxMenuItem",
	"javax/swing/JComboBox",
	"javax/swing/JComponent",
	"javax/swing/JDialog",
	"javax/swing/JFrame",
	"javax/swing/JLabel",
	"javax/swing/JLayeredPane",
	"javax/swing/JList",
	"javax/swing/JMenu",
	"javax/swing/JMenuBar",
	"javax/swing/JOptionPane",
	"javax/swing/JMenuItem",
	"javax/swing/JRootPane",
	"javax/swing/JPanel",
	"javax/swing/JPopupMenu",
	"javax/swing/JProgressBar",
	"javax/swing/JRadioButton",
	"javax/swing/JRadioButtonMenuItem",
	"javax/swing/JRootPane",
	"javax/swing/JScrollBar",
	"javax/swing/JScrollPane",
	"javax/swing/JSlider",
	"javax/swing/JSplitPane",
	"javax/swing/JTabbedPane",
	"javax/swing/JTable",
	"javax/swing/JTextArea",
	"javax/swing/JTextField",
	"javax/swing/JToggleButton",
	"javax/swing/JToolBar",
	"javax/swing/JViewport",
	"javax/swing/JWindow",
	"javax/swing/KeyStroke",
	"javax/swing/ListModel",
	"javax/swing/ListSelectionModel",
	"javax/swing/LookAndFeel",
	"javax/swing/MenuElement",
	"javax/swing/SwingConstants",
	"javax/swing/SwingUtilities",
	"javax/swing/UIDefaults",
	"javax/swing/UIManager",
	"javax/swing/WindowConstants",
	"javax/swing/border/AbstractBorder",
	"javax/swing/border/BevelBorder",
	"javax/swing/border/BevelBorder$LoweredBevelBorder",
	"javax/swing/border/BevelBorder$RaisedBevelBorder",
	"javax/swing/border/Border",
	"javax/swing/border/CompoundBorder",
	"javax/swing/border/EmptyBorder",
	"javax/swing/border/EtchedBorder",
	"javax/swing/border/LineBorder",
	"javax/swing/border/MatteBorder",
	"javax/swing/border/TitledBorder",
	"javax/swing/event/ChangeEvent",
	"javax/swing/event/ChangeListener",
	"javax/swing/event/ListDataEvent",
	"javax/swing/event/ListDataListener",
	"javax/swing/event/ListSelectionEvent",
	"javax/swing/event/ListSelectionListener",
	"javax/swing/event/TableModelEvent",
	"javax/swing/event/TableModelListener",
	"javax/swing/plaf/ComponentUI",
	"javax/swing/plaf/PanelUI",
	"javax/swing/plaf/basic/BasicLookAndFeel",
	"javax/swing/plaf/metal/MetalLookAndFeel",
	"javax/swing/table/DefaultTableModel",
	"javax/swing/table/JTableHeader",
	"javax/swing/table/TableModel",
	"javax/swing/table/TableModelListener",
	"javax/swing/text/Document",
	"javax/swing/text/JTextComponent",
	"java/lang/Integer",
)

func swingIntrinsic(owner, name, desc, kind string, op int) *Intrinsic {
	runKind := kind
	recv := true
	if len(kind) == 2 && kind[0] == 's' {
		recv = false
		runKind = kind[1:]
	}
	sym, ret := "jc_awt_l", "i64"
	switch runKind {
	case "i":
		sym, ret = "jc_awt_i", "i32"
	case "v":
		sym, ret = "jc_awt_v", "void"
	}
	if !recv {
		switch runKind {
		case "i":
			sym = "jc_awts_i"
		case "l":
			sym = "jc_awts_l"
		case "v":
			sym = "jc_awts_v"
		}
	}
	params := make([]string, 0, 16)
	if recv {
		params = append(params, "i64")
	}
	for i := 0; i < 15; i++ {
		params = append(params, "i64")
	}
	extra := make([]string, 0, 15)
	for i := java2dArgCount(desc); i < 14; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", op))
	return &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: recv, Recv: recv, Requires: swingReq, Extra: extra}
}

func init() {
	defs := map[string]builtinDef{
		"javax/swing/SwingConstants":                        {Name: "javax/swing/SwingConstants", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/WindowConstants":                       {Name: "javax/swing/WindowConstants", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/JComponent":                            {Name: "javax/swing/JComponent", Super: "java/awt/Container", Size: 16},
		"javax/swing/JPanel":                                {Name: "javax/swing/JPanel", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JRootPane":                             {Name: "javax/swing/JRootPane", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JLayeredPane":                          {Name: "javax/swing/JLayeredPane", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JWindow":                               {Name: "javax/swing/JWindow", Super: "java/awt/Window", Size: 16},
		"javax/swing/JFrame":                                {Name: "javax/swing/JFrame", Super: "java/awt/Frame", Size: 16},
		"javax/swing/JDialog":                               {Name: "javax/swing/JDialog", Super: "java/awt/Dialog", Size: 16},
		"javax/swing/AbstractButton":                        {Name: "javax/swing/AbstractButton", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JButton":                               {Name: "javax/swing/JButton", Super: "javax/swing/AbstractButton", Size: 16},
		"javax/swing/JToggleButton":                         {Name: "javax/swing/JToggleButton", Super: "javax/swing/AbstractButton", Size: 16},
		"javax/swing/JCheckBox":                             {Name: "javax/swing/JCheckBox", Super: "javax/swing/JToggleButton", Size: 16},
		"javax/swing/JRadioButton":                          {Name: "javax/swing/JRadioButton", Super: "javax/swing/JToggleButton", Size: 16},
		"javax/swing/JLabel":                                {Name: "javax/swing/JLabel", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/text/JTextComponent":                   {Name: "javax/swing/text/JTextComponent", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JTextField":                            {Name: "javax/swing/JTextField", Super: "javax/swing/text/JTextComponent", Size: 16},
		"javax/swing/JPasswordField":                        {Name: "javax/swing/JPasswordField", Super: "javax/swing/JTextField", Size: 16},
		"javax/swing/JTextArea":                             {Name: "javax/swing/JTextArea", Super: "javax/swing/text/JTextComponent", Size: 16},
		"javax/swing/JComboBox":                             {Name: "javax/swing/JComboBox", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JList":                                 {Name: "javax/swing/JList", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JScrollPane":                           {Name: "javax/swing/JScrollPane", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JViewport":                             {Name: "javax/swing/JViewport", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JScrollBar":                            {Name: "javax/swing/JScrollBar", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JSlider":                               {Name: "javax/swing/JSlider", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JProgressBar":                          {Name: "javax/swing/JProgressBar", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JTable":                                {Name: "javax/swing/JTable", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JTabbedPane":                           {Name: "javax/swing/JTabbedPane", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JSplitPane":                            {Name: "javax/swing/JSplitPane", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JToolBar":                              {Name: "javax/swing/JToolBar", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JMenuBar":                              {Name: "javax/swing/JMenuBar", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JPopupMenu":                            {Name: "javax/swing/JPopupMenu", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JMenuItem":                             {Name: "javax/swing/JMenuItem", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/JMenu":                                 {Name: "javax/swing/JMenu", Super: "javax/swing/JMenuItem", Size: 16},
		"javax/swing/JCheckBoxMenuItem":                     {Name: "javax/swing/JCheckBoxMenuItem", Super: "javax/swing/JMenuItem", Size: 16},
		"javax/swing/JRadioButtonMenuItem":                  {Name: "javax/swing/JRadioButtonMenuItem", Super: "javax/swing/JMenuItem", Size: 16},
		"javax/swing/Box":                                   {Name: "javax/swing/Box", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/Box$Filler":                            {Name: "javax/swing/Box$Filler", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/Icon":                                  {Name: "javax/swing/Icon", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/ImageIcon":                             {Name: "javax/swing/ImageIcon", Super: "java/lang/Object", Size: 16},
		"javax/swing/Action":                                {Name: "javax/swing/Action", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/AbstractAction":                        {Name: "javax/swing/AbstractAction", Super: "java/lang/Object", Size: 16},
		"javax/swing/ButtonGroup":                           {Name: "javax/swing/ButtonGroup", Super: "java/lang/Object", Size: 16},
		"javax/swing/ButtonModel":                           {Name: "javax/swing/ButtonModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/DefaultButtonModel":                    {Name: "javax/swing/DefaultButtonModel", Super: "java/lang/Object", Size: 16},
		"javax/swing/BoundedRangeModel":                     {Name: "javax/swing/BoundedRangeModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/ListModel":                             {Name: "javax/swing/ListModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/DefaultListModel":                      {Name: "javax/swing/DefaultListModel", Super: "java/lang/Object", Size: 16},
		"javax/swing/ComboBoxModel":                         {Name: "javax/swing/ComboBoxModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/DefaultComboBoxModel":                  {Name: "javax/swing/DefaultComboBoxModel", Super: "javax/swing/DefaultListModel", Size: 16},
		"javax/swing/ListSelectionModel":                    {Name: "javax/swing/ListSelectionModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/table/TableModel":                      {Name: "javax/swing/table/TableModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/table/DefaultTableModel":               {Name: "javax/swing/table/DefaultTableModel", Super: "java/lang/Object", Size: 16},
		"javax/swing/table/JTableHeader":                    {Name: "javax/swing/table/JTableHeader", Super: "javax/swing/JComponent", Size: 16},
		"javax/swing/table/TableColumnModel":                {Name: "javax/swing/table/TableColumnModel", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/text/Document":                         {Name: "javax/swing/text/Document", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/event/ChangeEvent":                     {Name: "javax/swing/event/ChangeEvent", Super: "java/util/EventObject", Size: 16},
		"javax/swing/event/ChangeListener":                  {Name: "javax/swing/event/ChangeListener", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/event/ListSelectionEvent":              {Name: "javax/swing/event/ListSelectionEvent", Super: "java/util/EventObject", Size: 16},
		"javax/swing/event/ListSelectionListener":           {Name: "javax/swing/event/ListSelectionListener", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/event/ListDataEvent":                   {Name: "javax/swing/event/ListDataEvent", Super: "java/util/EventObject", Size: 16},
		"javax/swing/event/ListDataListener":                {Name: "javax/swing/event/ListDataListener", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/event/TableModelEvent":                 {Name: "javax/swing/event/TableModelEvent", Super: "java/util/EventObject", Size: 16},
		"javax/swing/event/TableModelListener":              {Name: "javax/swing/event/TableModelListener", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/border/Border":                         {Name: "javax/swing/border/Border", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/swing/border/AbstractBorder":                 {Name: "javax/swing/border/AbstractBorder", Super: "java/lang/Object", Size: 16},
		"javax/swing/border/EmptyBorder":                    {Name: "javax/swing/border/EmptyBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/LineBorder":                     {Name: "javax/swing/border/LineBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/BevelBorder":                    {Name: "javax/swing/border/BevelBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/BevelBorder$RaisedBevelBorder":  {Name: "javax/swing/border/BevelBorder$RaisedBevelBorder", Super: "javax/swing/border/BevelBorder", Size: 16},
		"javax/swing/border/BevelBorder$LoweredBevelBorder": {Name: "javax/swing/border/BevelBorder$LoweredBevelBorder", Super: "javax/swing/border/BevelBorder", Size: 16},
		"javax/swing/border/EtchedBorder":                   {Name: "javax/swing/border/EtchedBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/MatteBorder":                    {Name: "javax/swing/border/MatteBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/CompoundBorder":                 {Name: "javax/swing/border/CompoundBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/border/TitledBorder":                   {Name: "javax/swing/border/TitledBorder", Super: "javax/swing/border/AbstractBorder", Size: 16},
		"javax/swing/KeyStroke":                             {Name: "javax/swing/KeyStroke", Super: "java/lang/Object", Size: 16},
		"javax/swing/UIManager":                             {Name: "javax/swing/UIManager", Super: "java/lang/Object", Size: 16},
		"javax/swing/UIDefaults":                            {Name: "javax/swing/UIDefaults", Super: "java/util/HashMap", Size: 16},
		"javax/swing/LookAndFeel":                           {Name: "javax/swing/LookAndFeel", Super: "java/lang/Object", Size: 16},
		"javax/swing/plaf/ComponentUI":                      {Name: "javax/swing/plaf/ComponentUI", Super: "java/lang/Object", Size: 16},
		"javax/swing/plaf/PanelUI":                          {Name: "javax/swing/plaf/PanelUI", Super: "javax/swing/plaf/ComponentUI", Size: 16},
		"javax/swing/plaf/basic/BasicLookAndFeel":           {Name: "javax/swing/plaf/basic/BasicLookAndFeel", Super: "javax/swing/LookAndFeel", Size: 16},
		"javax/swing/plaf/metal/MetalLookAndFeel":           {Name: "javax/swing/plaf/metal/MetalLookAndFeel", Super: "javax/swing/plaf/basic/BasicLookAndFeel", Size: 16},
		"javax/swing/SwingUtilities":                        {Name: "javax/swing/SwingUtilities", Super: "java/lang/Object", Size: 8},
		"javax/swing/ActionMap":                             {Name: "javax/swing/ActionMap", Super: "java/lang/Object", Size: 16},
		"javax/swing/InputMap":                              {Name: "javax/swing/InputMap", Super: "java/lang/Object", Size: 16},
		"javax/swing/MenuElement":                           {Name: "javax/swing/MenuElement", Super: "java/lang/Object", Size: 8, IsIface: true},
	}
	for name, def := range defs {
		builtinDefs[name] = def
	}
	for name, list := range map[string][]string{
		"javax/swing/JComponent":                  {"java/io/Serializable"},
		"javax/swing/AbstractButton":              {"java/awt/ItemSelectable", "javax/swing/SwingConstants"},
		"javax/swing/JLabel":                      {"javax/swing/SwingConstants"},
		"javax/swing/JProgressBar":                {"javax/swing/SwingConstants"},
		"javax/swing/JSlider":                     {"javax/swing/SwingConstants"},
		"javax/swing/JScrollBar":                  {"javax/swing/SwingConstants", "java/awt/Adjustable"},
		"javax/swing/JTabbedPane":                 {"javax/swing/SwingConstants"},
		"javax/swing/JSplitPane":                  {"javax/swing/SwingConstants"},
		"javax/swing/JFrame":                      {"javax/swing/WindowConstants", "javax/swing/SwingConstants"},
		"javax/swing/JDialog":                     {"javax/swing/WindowConstants", "javax/swing/SwingConstants"},
		"javax/swing/JWindow":                     {"javax/swing/WindowConstants", "javax/swing/SwingConstants"},
		"javax/swing/ImageIcon":                   {"javax/swing/Icon", "java/io/Serializable"},
		"javax/swing/AbstractAction":              {"javax/swing/Action", "java/io/Serializable", "java/lang/Cloneable"},
		"javax/swing/DefaultListModel":            {"javax/swing/ListModel"},
		"javax/swing/DefaultComboBoxModel":        {"javax/swing/ComboBoxModel"},
		"javax/swing/DefaultButtonModel":          {"javax/swing/ButtonModel"},
		"javax/swing/plaf/metal/MetalLookAndFeel": {"javax/swing/LookAndFeel"},
	} {
		builtinIfaces[name] = list
	}
	for name, ms := range map[string][][2]string{
		"javax/swing/Icon":                        {{"paintIcon", "(Ljava/awt/Component;Ljava/awt/Graphics;II)V"}, {"getIconWidth", "()I"}, {"getIconHeight", "()I"}},
		"javax/swing/Action":                      {{"actionPerformed", "(Ljava/awt/event/ActionEvent;)V"}, {"getValue", "(Ljava/lang/String;)Ljava/lang/Object;"}, {"putValue", "(Ljava/lang/String;Ljava/lang/Object;)V"}, {"setEnabled", "(Z)V"}, {"isEnabled", "()Z"}},
		"javax/swing/ButtonModel":                 {{"isArmed", "()Z"}, {"isSelected", "()Z"}, {"isEnabled", "()Z"}, {"isPressed", "()Z"}, {"isRollover", "()Z"}, {"setArmed", "(Z)V"}, {"setSelected", "(Z)V"}, {"setEnabled", "(Z)V"}, {"setPressed", "(Z)V"}, {"setRollover", "(Z)V"}, {"setActionCommand", "(Ljava/lang/String;)V"}, {"getActionCommand", "()Ljava/lang/String;"}, {"setGroup", "(Ljavax/swing/ButtonGroup;)V"}, {"addActionListener", "(Ljava/awt/event/ActionListener;)V"}, {"removeActionListener", "(Ljava/awt/event/ActionListener;)V"}, {"addItemListener", "(Ljava/awt/event/ItemListener;)V"}, {"removeItemListener", "(Ljava/awt/event/ItemListener;)V"}, {"addChangeListener", "(Ljavax/swing/event/ChangeListener;)V"}, {"removeChangeListener", "(Ljavax/swing/event/ChangeListener;)V"}},
		"javax/swing/BoundedRangeModel":           {{"getMinimum", "()I"}, {"setMinimum", "(I)V"}, {"getMaximum", "()I"}, {"setMaximum", "(I)V"}, {"getValue", "()I"}, {"setValue", "(I)V"}, {"getValueIsAdjusting", "()Z"}, {"setValueIsAdjusting", "(Z)V"}, {"getExtent", "()I"}, {"setExtent", "(I)V"}, {"addChangeListener", "(Ljavax/swing/event/ChangeListener;)V"}, {"removeChangeListener", "(Ljavax/swing/event/ChangeListener;)V"}},
		"javax/swing/ListModel":                   {{"getSize", "()I"}, {"getElementAt", "(I)Ljava/lang/Object;"}, {"addListDataListener", "(Ljavax/swing/event/ListDataListener;)V"}, {"removeListDataListener", "(Ljavax/swing/event/ListDataListener;)V"}},
		"javax/swing/ComboBoxModel":               {{"setSelectedItem", "(Ljava/lang/Object;)V"}, {"getSelectedItem", "()Ljava/lang/Object;"}},
		"javax/swing/ListSelectionModel":          {{"setSelectionInterval", "(II)V"}, {"addSelectionInterval", "(II)V"}, {"removeSelectionInterval", "(II)V"}, {"getMinSelectionIndex", "()I"}, {"getMaxSelectionIndex", "()I"}, {"isSelectedIndex", "(I)Z"}, {"getAnchorSelectionIndex", "()I"}, {"setAnchorSelectionIndex", "(I)V"}, {"getLeadSelectionIndex", "()I"}, {"setLeadSelectionIndex", "(I)V"}, {"clearSelection", "()V"}, {"isSelectionEmpty", "()Z"}, {"insertIndexInterval", "(IIZ)V"}, {"removeIndexInterval", "(II)V"}, {"setValueIsAdjusting", "(Z)V"}, {"getValueIsAdjusting", "()Z"}, {"setSelectionMode", "(I)V"}, {"getSelectionMode", "()I"}, {"addListSelectionListener", "(Ljavax/swing/event/ListSelectionListener;)V"}, {"removeListSelectionListener", "(Ljavax/swing/event/ListSelectionListener;)V"}},
		"javax/swing/table/TableModel":            {{"getRowCount", "()I"}, {"getColumnCount", "()I"}, {"getColumnName", "(I)Ljava/lang/String;"}, {"getValueAt", "(II)Ljava/lang/Object;"}, {"setValueAt", "(Ljava/lang/Object;II)V"}, {"isCellEditable", "(II)Z"}, {"addTableModelListener", "(Ljavax/swing/event/TableModelListener;)V"}, {"removeTableModelListener", "(Ljavax/swing/event/TableModelListener;)V"}},
		"javax/swing/table/TableColumnModel":      {{"getColumnCount", "()I"}, {"getColumn", "(I)Ljavax/swing/table/TableColumn;"}, {"addColumn", "(Ljavax/swing/table/TableColumn;)V"}, {"removeColumn", "(Ljavax/swing/table/TableColumn;)V"}},
		"javax/swing/text/Document":               {{"getLength", "()I"}, {"getText", "(II)Ljava/lang/String;"}, {"insertString", "(ILjava/lang/String;Ljavax/swing/text/AttributeSet;)V"}, {"remove", "(II)V"}},
		"javax/swing/MenuElement":                 {{"getComponent", "()Ljava/awt/Component;"}, {"processMouseEvent", "(Ljava/awt/event/MouseEvent;[Ljavax/swing/MenuElement;[Ljavax/swing/MenuElement;)V"}},
		"javax/swing/border/Border":               {{"paintBorder", "(Ljava/awt/Component;Ljava/awt/Graphics;IIII)V"}, {"getBorderInsets", "(Ljava/awt/Component;)Ljava/awt/Insets;"}, {"getBorderInsets", "(Ljava/awt/Component;Ljava/awt/Insets;)Ljava/awt/Insets;"}, {"isBorderOpaque", "()Z"}, {"getInteriorRectangle", "(Ljava/awt/Component;IIII)Ljava/awt/Rectangle;"}},
		"javax/swing/event/ChangeListener":        {{"stateChanged", "(Ljavax/swing/event/ChangeEvent;)V"}},
		"javax/swing/event/ListSelectionListener": {{"valueChanged", "(Ljavax/swing/event/ListSelectionEvent;)V"}},
		"javax/swing/event/ListDataListener":      {{"intervalAdded", "(Ljavax/swing/event/ListDataEvent;)V"}, {"intervalRemoved", "(Ljavax/swing/event/ListDataEvent;)V"}, {"contentsChanged", "(Ljavax/swing/event/ListDataEvent;)V"}},
		"javax/swing/event/TableModelListener":    {{"tableChanged", "(Ljavax/swing/event/TableModelEvent;)V"}},
	} {
		d := builtinDefs[name]
		d.Methods = ms
		builtinDefs[name] = d
	}
	// Integer constants.
	ints := map[string]int{
		"javax/swing/SwingConstants.CENTER":                          0,
		"javax/swing/SwingConstants.TOP":                             1,
		"javax/swing/SwingConstants.LEFT":                            2,
		"javax/swing/SwingConstants.BOTTOM":                          3,
		"javax/swing/SwingConstants.RIGHT":                           4,
		"javax/swing/SwingConstants.NORTH":                           1,
		"javax/swing/SwingConstants.SOUTH":                           5,
		"javax/swing/SwingConstants.EAST":                            3,
		"javax/swing/SwingConstants.WEST":                            7,
		"javax/swing/SwingConstants.NORTH_EAST":                      2,
		"javax/swing/SwingConstants.NORTH_WEST":                      8,
		"javax/swing/SwingConstants.SOUTH_EAST":                      4,
		"javax/swing/SwingConstants.SOUTH_WEST":                      6,
		"javax/swing/SwingConstants.HORIZONTAL":                      0,
		"javax/swing/SwingConstants.VERTICAL":                        1,
		"javax/swing/SwingConstants.LEADING":                         10,
		"javax/swing/SwingConstants.TRAILING":                        11,
		"javax/swing/WindowConstants.DO_NOTHING_ON_CLOSE":            0,
		"javax/swing/WindowConstants.HIDE_ON_CLOSE":                  1,
		"javax/swing/WindowConstants.DISPOSE_ON_CLOSE":               2,
		"javax/swing/WindowConstants.EXIT_ON_CLOSE":                  3,
		"javax/swing/JSplitPane.HORIZONTAL_SPLIT":                    1,
		"javax/swing/JSplitPane.VERTICAL_SPLIT":                      0,
		"javax/swing/JSplitPane.LEFT":                                2,
		"javax/swing/JSplitPane.RIGHT":                               4,
		"javax/swing/JSplitPane.TOP":                                 1,
		"javax/swing/JSplitPane.BOTTOM":                              3,
		"javax/swing/JSplitPane.DIVIDER_SIZE_DEFAULT":                10,
		"javax/swing/JList.SINGLE_SELECTION":                         0,
		"javax/swing/JList.SINGLE_INTERVAL_SELECTION":                1,
		"javax/swing/JList.MULTIPLE_INTERVAL_SELECTION":              2,
		"javax/swing/ListSelectionModel.SINGLE_SELECTION":            0,
		"javax/swing/ListSelectionModel.SINGLE_INTERVAL_SELECTION":   1,
		"javax/swing/ListSelectionModel.MULTIPLE_INTERVAL_SELECTION": 2,
		"javax/swing/JTable.AUTO_RESIZE_OFF":                         0,
		"javax/swing/JTable.AUTO_RESIZE_NEXT_COLUMN":                 1,
		"javax/swing/JTable.AUTO_RESIZE_SUBSEQUENT_COLUMNS":          2,
		"javax/swing/JTable.AUTO_RESIZE_LAST_COLUMN":                 3,
		"javax/swing/JTable.AUTO_RESIZE_ALL_COLUMNS":                 4,
		"javax/swing/border/BevelBorder.RAISED":                      0,
		"javax/swing/border/BevelBorder.LOWERED":                     1,
		"javax/swing/border/EtchedBorder.RAISED":                     0,
		"javax/swing/border/EtchedBorder.LOWERED":                    1,
		"javax/swing/border/TitledBorder.DEFAULT_JUSTIFICATION":      0,
		"javax/swing/border/TitledBorder.DEFAULT_POSITION":           0,
		"javax/swing/border/TitledBorder.LEFT":                       1,
		"javax/swing/border/TitledBorder.CENTER":                     2,
		"javax/swing/border/TitledBorder.RIGHT":                      3,
		"javax/swing/border/TitledBorder.TOP":                        4,
		"javax/swing/border/TitledBorder.BOTTOM":                     6,
		"javax/swing/border/TitledBorder.ABOVE_TOP":                  1,
		"javax/swing/border/TitledBorder.ABOVE_BOTTOM":               2,
		"javax/swing/border/TitledBorder.BELOW_TOP":                  3,
		"javax/swing/border/TitledBorder.BELOW_BOTTOM":               5,
	}
	for _, cls := range []string{"JFrame", "JDialog", "JWindow"} {
		for n, v := range map[string]int{"DO_NOTHING_ON_CLOSE": 0, "HIDE_ON_CLOSE": 1, "DISPOSE_ON_CLOSE": 2, "EXIT_ON_CLOSE": 3} {
			ints["javax/swing/"+cls+"."+n] = v
		}
	}
	for _, cls := range []string{"JLabel", "JButton", "JCheckBox", "JRadioButton", "JToggleButton", "AbstractButton"} {
		for n, v := range map[string]int{"CENTER": 0, "TOP": 1, "LEFT": 2, "BOTTOM": 3, "RIGHT": 4, "LEADING": 10, "TRAILING": 11, "HORIZONTAL": 0, "VERTICAL": 1} {
			ints["javax/swing/"+cls+"."+n] = v
		}
	}
	for _, cls := range []string{"JProgressBar", "JSlider", "JScrollBar", "JToolBar"} {
		ints["javax/swing/"+cls+".HORIZONTAL"] = 0
		ints["javax/swing/"+cls+".VERTICAL"] = 1
	}
	for k, v := range ints {
		staticKinds[k] = fmt.Sprintf("lit_%d", v)
	}
	// Swing string constants (AWT static string table indices 16+).
	strs := map[string]int{
		"javax/swing/Action.NAME":                         16,
		"javax/swing/Action.DEFAULT":                      16,
		"javax/swing/Action.SHORT_DESCRIPTION":            17,
		"javax/swing/Action.LONG_DESCRIPTION":             18,
		"javax/swing/Action.SMALL_ICON":                   19,
		"javax/swing/Action.ACTION_COMMAND_KEY":           20,
		"javax/swing/Action.ACCELERATOR_KEY":              21,
		"javax/swing/Action.MNEMONIC_KEY":                 22,
		"javax/swing/Action.SELECTED_KEY":                 23,
		"javax/swing/Action.ENABLED":                      24,
		"javax/swing/Action.DISPLAYED_MNEMONIC_INDEX_KEY": 25,
		"javax/swing/AbstractAction.NAME":                 16,
		"javax/swing/AbstractAction.SHORT_DESCRIPTION":    17,
		"javax/swing/AbstractAction.LONG_DESCRIPTION":     18,
		"javax/swing/AbstractAction.SMALL_ICON":           19,
		"javax/swing/AbstractAction.ACTION_COMMAND_KEY":   20,
		"javax/swing/AbstractAction.ACCELERATOR_KEY":      21,
		"javax/swing/AbstractAction.MNEMONIC_KEY":         22,
		"javax/swing/AbstractAction.SELECTED_KEY":         23,
		"javax/swing/AbstractAction.ENABLED":              24,
	}
	for k, v := range strs {
		staticKinds[k] = fmt.Sprintf("awtstr_%d", v)
	}
	const swingOpBase = 1314 // after AWT/Java2D/DnD op ids
	for i, d := range swingOpDefs {
		intrinsics[intKey(d.owner, d.name, d.desc)] = swingIntrinsic(d.owner, d.name, d.desc, d.kind, swingOpBase+i)
	}
	// JMenuItem is not an AbstractButton in Swing, but declares the same
	// text/action/click listener surface; share their runtime operations.
	for _, m := range []struct{ name, desc string }{
		{"setText", "(Ljava/lang/String;)V"},
		{"getText", "()Ljava/lang/String;"},
		{"setActionCommand", "(Ljava/lang/String;)V"},
		{"getActionCommand", "()Ljava/lang/String;"},
		{"setMnemonic", "(C)V"},
		{"setMnemonic", "(I)V"},
		{"getMnemonic", "()I"},
		{"setEnabled", "(Z)V"},
		{"isEnabled", "()Z"},
		{"doClick", "()V"},
		{"doClick", "(I)V"},
		{"addActionListener", "(Ljava/awt/event/ActionListener;)V"},
		{"removeActionListener", "(Ljava/awt/event/ActionListener;)V"},
		{"getActionListeners", "()[Ljava/awt/event/ActionListener;"},
		{"setIcon", "(Ljavax/swing/Icon;)V"},
		{"getIcon", "()Ljavax/swing/Icon;"},
	} {
		if in, ok := intrinsics[intKey("javax/swing/AbstractButton", m.name, m.desc)]; ok {
			intrinsics[intKey("javax/swing/JMenuItem", m.name, m.desc)] = in
		}
	}
}
