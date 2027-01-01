#include <qpdf/Pl_Flate.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFEmbeddedFileDocumentHelper.hh>
#include <qpdf/QPDFFileSpecObjectHelper.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageLabelDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include "core/Assembler.hpp"

#include "core/ImagePage.hpp"
#include "core/Utf8.hpp"

import std;

namespace pdfkram
{

namespace
{

struct Input
{
    std::unique_ptr<QPDF>                       pdf;
    std::unique_ptr<QPDFAcroFormDocumentHelper> forms;
    std::unique_ptr<QPDFOutlineDocumentHelper>  outlines; // for resolveNamedDest(), not the bookmarks
    std::vector<QPDFPageObjectHelper>           pages;
    std::vector<bool>                           copied; // a page used twice needs a copy of its own
    std::map<QPDFObjGen, QPDFObjectHandle>      placed; // the output page each page went to first, for bookmarks
};

Input open_input(const Source& source)
{
    Input input;
    input.pdf = std::make_unique<QPDF>();
    input.pdf->processFile(to_utf8(source.path).c_str(), source.password.empty() ? nullptr : source.password.c_str());
    input.forms    = std::make_unique<QPDFAcroFormDocumentHelper>(*input.pdf);
    input.outlines = std::make_unique<QPDFOutlineDocumentHelper>(*input.pdf);
    input.pages    = QPDFPageDocumentHelper(*input.pdf).getAllPages();
    input.copied   = std::vector<bool>(input.pages.size(), false);
    return input;
}

// The names don't come along into the output, an explicit destination does with its page
void resolve_named_links(Input& input, QPDFPageObjectHelper page)
{
    QPDFObjectHandle annotations = page.getObjectHandle().getKey("/Annots");
    if (!annotations.isArray())
    {
        return;
    }
    for (QPDFObjectHandle annotation : annotations.getArrayAsVector())
    {
        if (!annotation.isDictionary() || !annotation.getKey("/Subtype").isNameAndEquals("/Link"))
        {
            continue;
        }
        QPDFObjectHandle holder = annotation;
        std::string      key    = "/Dest";
        if (!annotation.hasKey("/Dest"))
        {
            holder = annotation.getKey("/A");
            key    = "/D";
            if (!holder.isDictionary() || !holder.getKey("/S").isNameAndEquals("/GoTo"))
            {
                continue;
            }
        }
        const QPDFObjectHandle name = holder.getKey(key);
        if (!name.isName() && !name.isString())
        {
            continue;
        }
        QPDFObjectHandle destination = input.outlines->resolveNamedDest(name);
        // A name may lead to a dictionary holding the destination
        if (destination.isDictionary())
        {
            destination = destination.getKey("/D");
        }
        if (destination.isArray())
        {
            holder.replaceKey(key, destination);
        }
    }
}

// All uses of a page share its annotations, so changing them for one would change them on all
void copy_annotations(QPDF& pdf, QPDFObjectHandle page)
{
    QPDFObjectHandle annotations = page.getKey("/Annots");
    if (!annotations.isArray())
    {
        return;
    }

    std::map<QPDFObjGen, QPDFObjectHandle> copies;
    std::vector<QPDFObjectHandle>          own;
    for (QPDFObjectHandle annotation : annotations.getArrayAsVector())
    {
        if (!annotation.isDictionary())
        {
            continue;
        }
        QPDFObjectHandle copy = pdf.makeIndirectObject(annotation.shallowCopy());
        if (annotation.isIndirect())
        {
            copies.emplace(annotation.getObjGen(), copy);
        }
        own.push_back(copy);
    }
    for (QPDFObjectHandle copy : own)
    {
        if (copy.hasKey("/P"))
        {
            copy.replaceKey("/P", page);
        }
        for (const char* key : {"/Popup", "/Parent"})
        {
            const QPDFObjectHandle linked = copy.getKey(key);
            if (const auto it = linked.isIndirect() ? copies.find(linked.getObjGen()) : copies.end(); it != copies.end())
            {
                copy.replaceKey(key, it->second);
            }
        }
    }
    page.replaceKey("/Annots", QPDFObjectHandle::newArray(own));
}

// Names got resolved before copying, so a name that's still here didn't resolve in its own file
bool destination_is_alive(QPDFObjectHandle destination, const std::set<QPDFObjGen>& pages)
{
    if (!destination.isArray() || destination.getArrayNItems() == 0)
    {
        return false;
    }
    QPDFObjectHandle target = destination.getArrayItem(0);
    // Remote destinations point with a page number, those stay
    return target.isInteger() || pages.contains(target.getObjGen());
}

// A link to a page that's left out would pull that page into the file as an unreachable object,
// and clicking it would do nothing
void remove_dead_links(QPDF& pdf)
{
    std::set<QPDFObjGen> pages;
    for (QPDFObjectHandle page : pdf.getAllPages())
    {
        pages.insert(page.getObjGen());
    }

    for (QPDFObjectHandle page : pdf.getAllPages())
    {
        QPDFObjectHandle annotations = page.getKey("/Annots");
        if (!annotations.isArray())
        {
            continue;
        }

        std::vector<QPDFObjectHandle> kept;
        bool                          removed = false;
        for (QPDFObjectHandle annotation : annotations.getArrayAsVector())
        {
            bool dead = false;
            if (annotation.isDictionary() && annotation.getKey("/Subtype").isNameAndEquals("/Link"))
            {
                if (annotation.hasKey("/Dest"))
                {
                    dead = !destination_is_alive(annotation.getKey("/Dest"), pages);
                }
                else if (QPDFObjectHandle action = annotation.getKey("/A");
                         action.isDictionary() && action.getKey("/S").isNameAndEquals("/GoTo"))
                {
                    dead = !destination_is_alive(action.getKey("/D"), pages);
                }
            }
            if (dead)
            {
                removed = true;
            }
            else
            {
                kept.push_back(annotation);
            }
        }
        if (removed)
        {
            page.replaceKey("/Annots", QPDFObjectHandle::newArray(kept));
        }
    }
}

// Strings are copied byte for byte, they may be UTF-16 or PDFDocEncoding
void copy_document_info(QPDF& pdf, const Input& input)
{
    QPDFObjectHandle info = input.pdf->getTrailer().getKey("/Info");
    if (info.isDictionary())
    {
        QPDFObjectHandle copy = QPDFObjectHandle::newDictionary();
        for (const std::string& key : info.getKeys())
        {
            QPDFObjectHandle value = info.getKey(key);
            if (value.isString())
            {
                copy.replaceKey(key, QPDFObjectHandle::newString(value.getStringValue()));
            }
            else if (value.isName())
            {
                copy.replaceKey(key, QPDFObjectHandle::newName(value.getName()));
            }
        }
        pdf.getTrailer().replaceKey("/Info", pdf.makeIndirectObject(copy));
    }
    QPDFObjectHandle root = input.pdf->getRoot();
    if (QPDFObjectHandle metadata = root.getKey("/Metadata"); metadata.isStream())
    {
        pdf.getRoot().replaceKey("/Metadata", pdf.copyForeignObject(metadata));
    }
    if (QPDFObjectHandle language = root.getKey("/Lang"); language.isString())
    {
        pdf.getRoot().replaceKey("/Lang", QPDFObjectHandle::newString(language.getStringValue()));
    }
}

// /PieceInfo is the private data the app that made a page keeps in it
void remove_metadata(QPDF& pdf)
{
    pdf.getTrailer().removeKey("/Info");
    for (QPDFObjectHandle object : pdf.getAllObjects())
    {
        QPDFObjectHandle dict = object.isStream() ? object.getDict() : object;
        if (!dict.isDictionary())
        {
            continue;
        }
        dict.removeKey("/Metadata");
        dict.removeKey("/PieceInfo");
    }
}

struct Outline
{
    std::string          title;
    QPDFObjectHandle     destination; // null for one that only groups others
    QPDFObjectHandle     action;      // for one leading out of the document, e.g. to a web page
    bool                 open = false;
    QPDFObjectHandle     color; // null for the viewer's own
    int                  style = 0;
    std::vector<Outline> kids;
};

// Keeps the view of an explicit destination (/XYZ, /FitH, ...), anything else becomes /Fit
QPDFObjectHandle move_destination(QPDFObjectHandle destination, QPDFObjectHandle page)
{
    std::vector<QPDFObjectHandle> items{page};
    if (destination.isArray() && destination.getArrayNItems() >= 2 && destination.getArrayItem(1).isName())
    {
        for (int i = 1; i < destination.getArrayNItems(); ++i)
        {
            QPDFObjectHandle item = destination.getArrayItem(i);
            if (item.isName())
            {
                items.push_back(QPDFObjectHandle::newName(item.getName()));
            }
            else if (item.isInteger())
            {
                items.push_back(QPDFObjectHandle::newInteger(item.getIntValue()));
            }
            else if (item.isReal())
            {
                items.push_back(QPDFObjectHandle::newReal(item.getNumericValue(), 4));
            }
            else
            {
                items.push_back(QPDFObjectHandle::newNull());
            }
        }
    }
    else
    {
        items.push_back(QPDFObjectHandle::newName("/Fit"));
    }
    return QPDFObjectHandle::newArray(items);
}

// A bookmark whose page is left out hands its children up a level. One without a destination
// stays as a group as long as it keeps a child.
std::vector<Outline> kept_outlines(std::vector<QPDFOutlineObjectHelper> items, const Input& input, int depth = 0)
{
    std::vector<Outline> kept;
    for (QPDFOutlineObjectHelper& item : items)
    {
        // A damaged file may have a loop in its outline
        std::vector<Outline> kids = depth < 64 ? kept_outlines(item.getKids(), input, depth + 1) : std::vector<Outline>{};
        QPDFObjectHandle page = item.getDestPage();
        const auto       it   = page.isDictionary() ? input.placed.find(page.getObjGen()) : input.placed.end();
        // One that opens a web page or a file stays, whatever pages come along
        const QPDFObjectHandle action = item.getObjectHandle().getKey("/A");
        const bool             away   = action.isDictionary() && action.getKey("/S").isName() &&
                                        !action.getKey("/S").isNameAndEquals("/GoTo");
        const bool             group  = item.getDest().isNull() && !kids.empty();
        if (it == input.placed.end() && !group && !away)
        {
            std::ranges::move(kids, std::back_inserter(kept));
            continue;
        }

        QPDFObjectHandle dict  = item.getObjectHandle();
        QPDFObjectHandle color = dict.getKey("/C");
        QPDFObjectHandle style = dict.getKey("/F");
        Outline          outline{
            .title       = item.getTitle(),
            .destination = it != input.placed.end() ? move_destination(item.getDest(), it->second)
                                                    : QPDFObjectHandle::newNull(),
            .open        = item.getCount() >= 0,
            .style       = style.isInteger() ? static_cast<int>(style.getIntValue()) & 3 : 0,
            .kids        = std::move(kids),
        };
        if (away)
        {
            // Plain values only, a reference would pull objects of the input along
            outline.action = QPDFObjectHandle::newDictionary();
            for (const std::string& key : action.getKeys())
            {
                const QPDFObjectHandle value = action.getKey(key);
                if (value.isName())
                {
                    outline.action.replaceKey(key, QPDFObjectHandle::newName(value.getName()));
                }
                else if (value.isString())
                {
                    outline.action.replaceKey(key, QPDFObjectHandle::newString(value.getStringValue()));
                }
                else if (value.isBool())
                {
                    outline.action.replaceKey(key, QPDFObjectHandle::newBool(value.getBoolValue()));
                }
                else if (value.isInteger())
                {
                    outline.action.replaceKey(key, QPDFObjectHandle::newInteger(value.getIntValue()));
                }
            }
        }
        if (color.isArray() && color.getArrayNItems() == 3)
        {
            outline.color = QPDFObjectHandle::newArray(
                std::vector<QPDFObjectHandle>{QPDFObjectHandle::newReal(color.getArrayItem(0).getNumericValue(), 3),
                                              QPDFObjectHandle::newReal(color.getArrayItem(1).getNumericValue(), 3),
                                              QPDFObjectHandle::newReal(color.getArrayItem(2).getNumericValue(), 3)});
        }
        kept.push_back(std::move(outline));
    }
    return kept;
}

// Returns how many bookmarks show below `parent` while it's open
long long link_outlines(QPDF& pdf, QPDFObjectHandle parent, const std::vector<Outline>& outlines)
{
    std::vector<QPDFObjectHandle> nodes;
    long long                     visible = 0;
    for (const Outline& outline : outlines)
    {
        QPDFObjectHandle node = pdf.makeIndirectObject(QPDFObjectHandle::newDictionary());
        node.replaceKey("/Title", QPDFObjectHandle::newUnicodeString(outline.title));
        node.replaceKey("/Parent", parent);
        if (!outline.destination.isNull())
        {
            node.replaceKey("/Dest", outline.destination);
        }
        else if (!outline.action.isNull())
        {
            node.replaceKey("/A", outline.action);
        }
        if (!outline.color.isNull())
        {
            node.replaceKey("/C", outline.color);
        }
        if (outline.style != 0)
        {
            node.replaceKey("/F", QPDFObjectHandle::newInteger(outline.style));
        }
        ++visible;
        if (!outline.kids.empty())
        {
            // A closed bookmark stores what would show once opened as a negative count
            const long long below = link_outlines(pdf, node, outline.kids);
            node.replaceKey("/Count", QPDFObjectHandle::newInteger(outline.open ? below : -below));
            visible += outline.open ? below : 0;
        }
        nodes.push_back(node);
    }
    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        if (i > 0)
        {
            nodes[i].replaceKey("/Prev", nodes[i - 1]);
        }
        if (i + 1 < nodes.size())
        {
            nodes[i].replaceKey("/Next", nodes[i + 1]);
        }
    }
    if (!nodes.empty())
    {
        parent.replaceKey("/First", nodes.front());
        parent.replaceKey("/Last", nodes.back());
    }
    return visible;
}

void add_outlines(QPDF& pdf, const std::vector<Input*>& inputs)
{
    std::vector<Outline> outlines;
    bool                 shown = false; // any input opened with the bookmarks panel
    for (const Input* input : inputs)
    {
        QPDFOutlineDocumentHelper helper(*input->pdf);
        if (!helper.hasOutlines())
        {
            continue;
        }
        std::ranges::move(kept_outlines(helper.getTopLevelOutlines(), *input), std::back_inserter(outlines));
        shown = shown || input->pdf->getRoot().getKey("/PageMode").isNameAndEquals("/UseOutlines");
    }
    if (outlines.empty())
    {
        return;
    }

    QPDFObjectHandle root = pdf.makeIndirectObject(QPDFObjectHandle::newDictionary());
    root.replaceKey("/Type", QPDFObjectHandle::newName("/Outlines"));
    root.replaceKey("/Count", QPDFObjectHandle::newInteger(link_outlines(pdf, root, outlines)));
    pdf.getRoot().replaceKey("/Outlines", root);
    if (shown)
    {
        pdf.getRoot().replaceKey("/PageMode", QPDFObjectHandle::newName("/UseOutlines"));
    }
}

// For a bookmark without a destination, the position of the first one below it with a page
std::optional<std::size_t> first_position(QPDFOutlineObjectHelper&                 item,
                                          const std::map<QPDFObjGen, std::size_t>& positions,
                                          int                                      depth = 0)
{
    if (!item.getDest().isNull())
    {
        QPDFObjectHandle page = item.getDestPage();
        const auto       it   = page.isDictionary() ? positions.find(page.getObjGen()) : positions.end();
        return it != positions.end() ? std::optional(it->second) : std::nullopt;
    }
    if (depth >= 64)
    {
        return std::nullopt;
    }
    for (QPDFOutlineObjectHelper& kid : item.getKids())
    {
        if (const std::optional<std::size_t> position = first_position(kid, positions, depth + 1))
        {
            return position;
        }
    }
    return std::nullopt;
}

QPDFObjectHandle make_blank_page(QPDF& pdf, const Source& source)
{
    return pdf.makeIndirectObject(QPDFObjectHandle::parse(
        std::format("<< /Type /Page /MediaBox [0 0 {} {}] /Resources << >> >>", source.width, source.height)));
}

// Keyed by the canonical path, so two sources of the same file share fonts and images in the output
Input& input_for(std::map<std::filesystem::path, Input>& inputs, const Source& source, std::vector<Input*>* order = nullptr)
{
    std::error_code       error;
    std::filesystem::path key = std::filesystem::weakly_canonical(source.path, error);
    if (error)
    {
        key = source.path;
    }
    auto it = inputs.find(key);
    if (it == inputs.end())
    {
        it = inputs.emplace(key, open_input(source)).first;
        if (order)
        {
            order->push_back(&it->second);
        }
    }
    return it->second;
}

// copyForeignObject() only takes indirect objects, so direct arrays and dictionaries are rebuilt
// around them
QPDFObjectHandle copy_foreign(QPDF& pdf, QPDFObjectHandle object)
{
    if (object.isIndirect())
    {
        return pdf.copyForeignObject(object);
    }
    if (object.isArray())
    {
        QPDFObjectHandle copy = QPDFObjectHandle::newArray();
        for (QPDFObjectHandle item : object.getArrayAsVector())
        {
            copy.appendItem(copy_foreign(pdf, item));
        }
        return copy;
    }
    if (object.isDictionary())
    {
        QPDFObjectHandle copy = QPDFObjectHandle::newDictionary();
        for (const std::string& key : object.getKeys())
        {
            copy.replaceKey(key, copy_foreign(pdf, object.getKey(key)));
        }
        return copy;
    }
    return object.shallowCopy();
}

// An e-invoice carries its XML as an attachment, so the attachments have to come along
void copy_attachments(QPDF& pdf, const std::vector<Input*>& inputs)
{
    QPDFEmbeddedFileDocumentHelper out(pdf);
    for (Input* input : inputs)
    {
        QPDFEmbeddedFileDocumentHelper in(*input->pdf);
        if (!in.hasEmbeddedFiles())
        {
            continue;
        }
        for (const auto& [name, file] : in.getEmbeddedFiles())
        {
            std::string unique = name;
            for (int number = 2; out.getEmbeddedFile(unique); ++number)
            {
                unique = std::format("{} ({})", name, number);
            }
            out.replaceEmbeddedFile(unique, QPDFFileSpecObjectHelper(copy_foreign(pdf, file->getObjectHandle())));
        }
    }
}

// Pages from files without labels get decimal labels with their position in the output
void add_page_labels(QPDF&                                   pdf,
                     std::map<std::filesystem::path, Input>& inputs,
                     std::span<const Source>                 sources,
                     std::span<const PageRef>                pages)
{
    std::map<const Input*, std::unique_ptr<QPDFPageLabelDocumentHelper>> helpers;
    std::vector<QPDFObjectHandle> numbers; // page index, label, page index, label, ...
    bool                          any = false;
    for (std::size_t i = 0; i < pages.size(); ++i)
    {
        const long long              at     = static_cast<long long>(i);
        const Source&                source = sources[pages[i].source];
        QPDFPageLabelDocumentHelper* labels = nullptr;
        if (source.kind == Source::Kind::Pdf)
        {
            const Input& input  = input_for(inputs, source);
            auto&        helper = helpers[&input];
            if (!helper)
            {
                helper = std::make_unique<QPDFPageLabelDocumentHelper>(*input.pdf);
            }
            if (helper->hasPageLabels())
            {
                labels = helper.get();
            }
        }
        if (labels)
        {
            any = true;
            labels->getLabelsForPageRange(pages[i].index, pages[i].index, at, numbers);
            continue;
        }
        // No new range when the decimal range before already counts up to this page
        const QPDFObjectHandle last = numbers.empty() ? QPDFObjectHandle::newNull() : numbers.back();
        if (last.isDictionary() && last.getKey("/S").isNameAndEquals("/D") && !last.getKey("/P").isString() &&
            last.getKey("/St").isInteger() &&
            last.getKey("/St").getIntValue() + (at - numbers[numbers.size() - 2].getIntValue()) == at + 1)
        {
            continue;
        }
        numbers.push_back(QPDFObjectHandle::newInteger(at));
        numbers.push_back(QPDFObjectHandle::parse(std::format("<< /S /D /St {} >>", at + 1)));
    }
    if (!any)
    {
        return;
    }

    QPDFObjectHandle nums = QPDFObjectHandle::newArray();
    for (QPDFObjectHandle number : numbers)
    {
        nums.appendItem(copy_foreign(pdf, number));
    }
    QPDFObjectHandle tree = QPDFObjectHandle::newDictionary();
    tree.replaceKey("/Nums", nums);
    pdf.getRoot().replaceKey("/PageLabels", pdf.makeIndirectObject(tree));
}

// The first file's default settings win, the layers of the others are appended with their own
// visibility
void merge_layers(QPDF& pdf, const std::vector<Input*>& inputs)
{
    const auto items = [](QPDFObjectHandle array)
    { return array.isArray() ? array.getArrayAsVector() : std::vector<QPDFObjectHandle>{}; };
    const auto append = [&](QPDFObjectHandle dict, const char* key, QPDFObjectHandle more)
    {
        if (!dict.getKey(key).isArray())
        {
            dict.replaceKey(key, QPDFObjectHandle::newArray());
        }
        QPDFObjectHandle array = dict.getKey(key);
        for (QPDFObjectHandle item : items(more))
        {
            array.appendItem(item);
        }
    };
    const auto contains = [&](QPDFObjectHandle array, QPDFObjectHandle item)
    {
        return std::ranges::any_of(items(array),
                                   [&](QPDFObjectHandle other)
                                   { return other.isIndirect() && other.getObjGen() == item.getObjGen(); });
    };

    QPDFObjectHandle merged;
    for (Input* input : inputs)
    {
        QPDFObjectHandle properties = input->pdf->getRoot().getKey("/OCProperties");
        if (!properties.isDictionary() || !properties.getKey("/OCGs").isArray())
        {
            continue;
        }
        QPDFObjectHandle copy = copy_foreign(pdf, properties);
        if (!copy.getKey("/D").isDictionary())
        {
            copy.replaceKey("/D", QPDFObjectHandle::newDictionary());
        }
        if (!merged.isInitialized())
        {
            merged = copy;
            continue;
        }

        QPDFObjectHandle into = merged.getKey("/D");
        QPDFObjectHandle from = copy.getKey("/D");
        if (into.getKey("/Order").isArray() || from.getKey("/Order").isArray())
        {
            if (!into.getKey("/Order").isArray())
            {
                into.replaceKey("/Order", merged.getKey("/OCGs").shallowCopy());
            }
            append(into, "/Order", from.getKey("/Order").isArray() ? from.getKey("/Order") : copy.getKey("/OCGs"));
        }
        append(merged, "/OCGs", copy.getKey("/OCGs"));
        append(into, "/RBGroups", from.getKey("/RBGroups"));
        append(into, "/Locked", from.getKey("/Locked"));

        // A layer is only listed under /ON or /OFF where it differs from the merged /BaseState
        const bool       starts_off = from.getKey("/BaseState").isNameAndEquals("/OFF");
        const bool       base_off   = into.getKey("/BaseState").isNameAndEquals("/OFF");
        QPDFObjectHandle listed     = from.getKey(starts_off ? "/ON" : "/OFF");
        for (QPDFObjectHandle group : items(copy.getKey("/OCGs")))
        {
            const bool shows = contains(listed, group) == starts_off;
            if (shows == base_off)
            {
                append(into, base_off ? "/ON" : "/OFF", QPDFObjectHandle::newArray({group}));
            }
        }
    }
    if (merged.isInitialized())
    {
        pdf.getRoot().replaceKey("/OCProperties", merged.isIndirect() ? merged : pdf.makeIndirectObject(merged));
    }
}

void copy_document_settings(QPDF& pdf, const Input& input)
{
    for (const char* key : {"/OutputIntents", "/ViewerPreferences"})
    {
        if (QPDFObjectHandle value = input.pdf->getRoot().getKey(key); value.isArray() || value.isDictionary())
        {
            pdf.getRoot().replaceKey(key, copy_foreign(pdf, value));
        }
    }
}

} // namespace

// Call before the PageRef's rotation. The content streams and images stay untouched, the page
// gets wrapped in a rotation and a smaller crop box.
void apply_adjust(QPDF& pdf, QPDFPageObjectHelper page, const PageAdjust& adjust)
{
    if (adjust.empty())
    {
        return;
    }

    const auto normalized = [](QPDFObjectHandle::Rectangle box)
    {
        if (box.llx > box.urx)
        {
            std::swap(box.llx, box.urx);
        }
        if (box.lly > box.ury)
        {
            std::swap(box.lly, box.ury);
        }
        return box;
    };
    const QPDFObjectHandle::Rectangle media = normalized(page.getMediaBox(false).getArrayAsRectangle());
    QPDFObjectHandle::Rectangle       box   = normalized(page.getCropBox(false, false).getArrayAsRectangle());
    box.llx                                 = std::max(box.llx, media.llx);
    box.lly                                 = std::max(box.lly, media.lly);
    box.urx                                 = std::min(box.urx, media.urx);
    box.ury                                 = std::min(box.ury, media.ury);
    if (box.llx >= box.urx || box.lly >= box.ury)
    {
        box = media;
    }
    const double width  = box.urx - box.llx;
    const double height = box.ury - box.lly;

    if (adjust.angle != 0.0)
    {
        // Clockwise as seen is the other way round in PDF's y-up space, whatever /Rotate shows
        const double radians = -adjust.angle * std::numbers::pi / 180.0;
        const double cos     = std::cos(radians);
        const double sin     = std::sin(radians);
        const double cx      = box.llx + width / 2.0;
        const double cy      = box.lly + height / 2.0;
        const double e       = cx - cos * cx + sin * cy;
        const double f       = cy - sin * cx - cos * cy;
        page.addPageContents(QPDFObjectHandle::newStream(&pdf,
                                                         std::format("q {:.6f} {:.6f} {:.6f} {:.6f} {:.4f} {:.4f} cm\n",
                                                                     cos,
                                                                     sin,
                                                                     -sin,
                                                                     cos,
                                                                     e,
                                                                     f)),
                             true);
        page.addPageContents(QPDFObjectHandle::newStream(&pdf, "\nQ\n"), false);

        // Appearances don't turn, so a /Rect only moves its middle, but /QuadPoints of highlighted
        // text turn corner by corner
        const auto turned = [&](double x, double y) { return std::pair{cos * x - sin * y + e, sin * x + cos * y + f}; };
        QPDFObjectHandle annotations = page.getObjectHandle().getKey("/Annots");
        for (QPDFObjectHandle annotation :
             annotations.isArray() ? annotations.getArrayAsVector() : std::vector<QPDFObjectHandle>{})
        {
            if (!annotation.isDictionary() || !annotation.getKey("/Rect").isArray() ||
                annotation.getKey("/Rect").getArrayNItems() != 4)
            {
                continue;
            }
            const QPDFObjectHandle::Rectangle rect = normalized(annotation.getKey("/Rect").getArrayAsRectangle());
            const auto [x, y]                      = turned((rect.llx + rect.urx) / 2.0, (rect.lly + rect.ury) / 2.0);
            const double half_width                = (rect.urx - rect.llx) / 2.0;
            const double half_height               = (rect.ury - rect.lly) / 2.0;
            annotation.replaceKey("/Rect",
                                  QPDFObjectHandle::newArray(
                                      QPDFObjectHandle::Rectangle(x - half_width, y - half_height, x + half_width, y + half_height)));
            const QPDFObjectHandle quads = annotation.getKey("/QuadPoints");
            if (quads.isArray() && quads.getArrayNItems() % 2 == 0)
            {
                std::vector<QPDFObjectHandle> points;
                for (int i = 0; i + 1 < quads.getArrayNItems(); i += 2)
                {
                    const auto [qx, qy] = turned(quads.getArrayItem(i).getNumericValue(),
                                                 quads.getArrayItem(i + 1).getNumericValue());
                    points.push_back(QPDFObjectHandle::newReal(qx, 4));
                    points.push_back(QPDFObjectHandle::newReal(qy, 4));
                }
                annotation.replaceKey("/QuadPoints", QPDFObjectHandle::newArray(points));
            }
        }
    }

    if (adjust.left == 0.0 && adjust.top == 0.0 && adjust.right == 0.0 && adjust.bottom == 0.0)
    {
        return;
    }
    // /Rotate maps the sides as shown onto other sides of the page's own space
    const QPDFObjectHandle rotate = page.getAttribute("/Rotate", false);
    const int turn = rotate.isInteger() ? ((static_cast<int>(rotate.getIntValue()) % 360 + 360) % 360) / 90 : 0;
    double    left = adjust.left, top = adjust.top, right = adjust.right, bottom = adjust.bottom;
    switch (turn)
    {
        case 1:
            left = adjust.top, top = adjust.right, right = adjust.bottom, bottom = adjust.left;
            break;
        case 2:
            left = adjust.right, top = adjust.bottom, right = adjust.left, bottom = adjust.top;
            break;
        case 3:
            left = adjust.bottom, top = adjust.left, right = adjust.top, bottom = adjust.right;
            break;
        default:
            break;
    }
    page.getObjectHandle().replaceKey("/CropBox",
                                      QPDFObjectHandle::newArray(QPDFObjectHandle::Rectangle(box.llx + left * width,
                                                                                             box.lly + bottom * height,
                                                                                             box.urx - right * width,
                                                                                             box.ury - top * height)));
}

// `pdf` reads from `inputs` until it's written. Returns the inputs in the order their first page
// went in.
static std::vector<Input*> build_pages(QPDF&                                   pdf,
                                       std::map<std::filesystem::path, Input>& inputs,
                                       std::span<const Source>                 sources,
                                       std::span<const PageRef>                pages)
{
    pdf.emptyPDF();
    QPDFPageDocumentHelper     out_pages(pdf);
    QPDFAcroFormDocumentHelper out_forms(pdf);
    std::vector<Input*>        order;
    // Each use copies the unturned page, so the pixels are stored once however often it's used
    std::map<std::pair<std::filesystem::path, int>, QPDFObjectHandle> image_pages;

    for (const PageRef& ref : pages)
    {
        if (ref.source >= sources.size())
        {
            throw std::runtime_error(
                std::format("Page refers to source {}, but there are only {}", ref.source, sources.size()));
        }

        if (sources[ref.source].kind == Source::Kind::Image)
        {
            auto made = image_pages.find({sources[ref.source].path, ref.index});
            if (made == image_pages.end())
            {
                made = image_pages
                           .emplace(std::pair{sources[ref.source].path, ref.index},
                                    make_image_page(pdf, sources[ref.source].path, ref.index))
                           .first;
            }
            out_pages.addPage(QPDFPageObjectHelper(made->second).shallowCopyPage(), false);
            apply_adjust(pdf, QPDFPageObjectHelper(pdf.getAllPages().back()), ref.adjust);
            if (ref.rotation != 0)
            {
                QPDFPageObjectHelper(pdf.getAllPages().back()).rotatePage(normalize_rotation(ref.rotation), true);
            }
            continue;
        }
        if (sources[ref.source].kind == Source::Kind::Blank)
        {
            out_pages.addPage(QPDFPageObjectHelper(make_blank_page(pdf, sources[ref.source])), false);
            apply_adjust(pdf, QPDFPageObjectHelper(pdf.getAllPages().back()), ref.adjust);
            if (ref.rotation != 0)
            {
                QPDFPageObjectHelper(pdf.getAllPages().back()).rotatePage(normalize_rotation(ref.rotation), true);
            }
            continue;
        }

        Input& input = input_for(inputs, sources[ref.source], &order);

        if (ref.index < 0 || static_cast<std::size_t>(ref.index) >= input.pages.size())
        {
            throw std::runtime_error(std::format("{} has no page {}", to_utf8(sources[ref.source].path), ref.index + 1));
        }

        QPDFPageObjectHelper page  = input.pages[static_cast<std::size_t>(ref.index)];
        const bool           again = input.copied[static_cast<std::size_t>(ref.index)];
        if (again)
        {
            page = page.shallowCopyPage();
        }
        else
        {
            resolve_named_links(input, page);
        }
        input.copied[static_cast<std::size_t>(ref.index)] = true;

        out_pages.addPage(page, false);
        // Copying an object again gives back the copy addPage() made
        QPDFObjectHandle new_page = pdf.copyForeignObject(page.getObjectHandle());
        input.placed.emplace(input.pages[static_cast<std::size_t>(ref.index)].getObjectHandle().getObjGen(), new_page);
        if (input.forms->hasAcroForm())
        {
            out_forms.fixCopiedAnnotations(new_page, page.getObjectHandle(), *input.forms);
        }
        // Straightening moves the annotations, and a later use of the page copies them from this one
        else if (again || ref.adjust.angle != 0.0)
        {
            copy_annotations(pdf, new_page);
        }
        apply_adjust(pdf, QPDFPageObjectHelper(new_page), ref.adjust);
        if (ref.rotation != 0)
        {
            QPDFPageObjectHelper(new_page).rotatePage(normalize_rotation(ref.rotation), true);
        }
    }
    return order;
}

CompressStats assemble(std::span<const Source>      sources,
                       std::span<const PageRef>     pages,
                       const std::filesystem::path& output,
                       const CompressOptions*       compression,
                       const ProgressHandler&       progress,
                       const WriteOptions&          writing)
{
    CompressStats stats;
    if (pages.empty())
    {
        throw std::runtime_error("There are no pages to write");
    }

    // The output may be one of the sources, which qpdf still reads from while writing
    std::filesystem::path temporary = output;
    temporary += ".pdfkram-tmp";

    try
    {
        std::map<std::filesystem::path, Input> inputs;
        QPDF                                   pdf;
        const std::vector<Input*>              order = build_pages(pdf, inputs, sources, pages);

        remove_dead_links(pdf);
        add_outlines(pdf, order);
        copy_attachments(pdf, order);
        merge_layers(pdf, order);
        add_page_labels(pdf, inputs, sources, pages);
        if (!order.empty())
        {
            copy_document_settings(pdf, *order.front());
        }
        if (writing.remove_metadata)
        {
            remove_metadata(pdf);
        }
        else if (!order.empty())
        {
            copy_document_info(pdf, *order.front());
        }
        if (compression)
        {
            stats = compress_images(pdf, *compression, progress);
        }
        else if (std::ranges::any_of(pages, [](const PageRef& ref) { return ref.compression.has_value(); }))
        {
            std::vector<std::optional<CompressOptions>> each;
            for (const PageRef& ref : pages)
            {
                each.push_back(ref.compression);
            }
            stats = compress_images(pdf, each, progress);
        }

        Pl_Flate::setCompressionLevel(9);
        // The writer keeps the pointer and reads the name again in write()
        const std::string name = to_utf8(temporary);
        QPDFWriter        writer(pdf, name.c_str());
        writer.setObjectStreamMode(qpdf_o_generate);
        writer.setLinearization(writing.linearize);
        if (progress)
        {
            writer.registerProgressReporter(std::make_shared<QPDFWriter::FunctionProgressReporter>(
                [&progress](int percent)
                {
                    progress({.stage = Progress::Stage::Writing, .done = static_cast<std::size_t>(percent), .total = 100});
                }));
        }
        writer.write();
    } catch (...)
    {
        std::error_code error;
        std::filesystem::remove(temporary, error);
        throw;
    }

    std::error_code error;
    std::filesystem::rename(temporary, output, error);
    if (error)
    {
        std::filesystem::remove(temporary, error);
        throw std::runtime_error(std::format("Can't write {}", to_utf8(output)));
    }
    return stats;
}

std::vector<ImageUse> analyze_document(std::span<const Source> sources, std::span<const PageRef> pages)
{
    std::map<std::filesystem::path, Input> inputs;
    QPDF                                   pdf;
    build_pages(pdf, inputs, sources, pages);
    return analyze_images(pdf);
}

CompressStats assemble(const Document&              document,
                       const std::filesystem::path& output,
                       const CompressOptions*       compression,
                       const WriteOptions&          writing)
{
    return assemble(document.sources(), document.pages(), output, compression, {}, writing);
}

std::vector<Bookmark> top_bookmarks(std::span<const Source> sources, std::span<const PageRef> pages)
{
    // emplace() keeps the first position of a page that's used twice
    std::map<std::filesystem::path, Input>              inputs;
    std::map<Input*, std::map<QPDFObjGen, std::size_t>> positions;
    std::vector<Input*>                                 order;
    for (std::size_t position = 0; position < pages.size(); ++position)
    {
        const PageRef& ref = pages[position];
        if (ref.source >= sources.size() || sources[ref.source].kind != Source::Kind::Pdf)
        {
            continue;
        }
        Input& input = input_for(inputs, sources[ref.source], &order);
        if (ref.index >= 0 && static_cast<std::size_t>(ref.index) < input.pages.size())
        {
            positions[&input].emplace(input.pages[static_cast<std::size_t>(ref.index)].getObjectHandle().getObjGen(),
                                      position);
        }
    }

    std::vector<Bookmark> bookmarks;
    for (Input* input : order)
    {
        const std::map<QPDFObjGen, std::size_t>& found = positions[input];
        QPDFOutlineDocumentHelper                helper(*input->pdf);
        std::vector<QPDFOutlineObjectHelper>     items = helper.getTopLevelOutlines();
        for (int depth = 0; items.size() == 1 && depth < 8; ++depth)
        {
            std::vector<QPDFOutlineObjectHelper> kids = items.front().getKids();
            if (kids.empty())
            {
                break;
            }
            items = std::move(kids);
        }
        for (QPDFOutlineObjectHelper& item : items)
        {
            if (const std::optional<std::size_t> position = first_position(item, found))
            {
                bookmarks.push_back({.title = item.getTitle(), .position = *position});
            }
        }
    }
    std::ranges::stable_sort(bookmarks, {}, &Bookmark::position);
    const auto [first, last] = std::ranges::unique(bookmarks, {}, &Bookmark::position);
    bookmarks.erase(first, last);
    return bookmarks;
}

std::vector<PagePart> parts_at_bookmarks(std::span<const Bookmark> bookmarks, std::size_t page_count, const std::string& untitled)
{
    std::vector<PagePart> parts;
    const auto            add = [&](std::string title, std::size_t from, std::size_t to)
    {
        PagePart part{.title = std::move(title)};
        for (std::size_t page = from; page < std::min(to, page_count); ++page)
        {
            part.pages.push_back(page);
        }
        if (!part.pages.empty())
        {
            parts.push_back(std::move(part));
        }
    };
    add(untitled, 0, bookmarks.empty() ? page_count : bookmarks.front().position);
    for (std::size_t i = 0; i < bookmarks.size(); ++i)
    {
        add(bookmarks[i].title, bookmarks[i].position, i + 1 < bookmarks.size() ? bookmarks[i + 1].position : page_count);
    }
    return parts;
}

std::string file_name_part(std::string_view title)
{
    constexpr std::size_t MaxLength = 80;
    std::string           name;
    std::size_t           length = 0;
    for (char c : title)
    {
        const auto byte = static_cast<unsigned char>(c);
        // A UTF-8 sequence counts once, at its first byte
        const bool starts = (byte & 0xC0) != 0x80;
        if (starts && length == MaxLength)
        {
            break;
        }
        length += starts ? 1 : 0;
        name += byte < 0x20 || std::string_view("<>:\"/\\|?*").contains(c) ? ' ' : c;
    }
    // Windows strips trailing dots and spaces, so a name of only those would be empty
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
    {
        name.pop_back();
    }
    while (!name.empty() && name.front() == ' ')
    {
        name.erase(name.begin());
    }
    return name.empty() ? "_" : name;
}

} // namespace pdfkram
