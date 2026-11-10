//
//  ColorUtil.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>
#include <unordered_map>
#include <cmath>
#include <cstdint>
#include <memory>



namespace md {

    class FactoryProvider;
    class Color;
	class GraphicsFactory;

	class ColorUtil  {

	private:
		const std::shared_ptr<GraphicsFactory> GRAPHICS_FACTORY;

	public:
        static ColorUtil& Instance();
        
		const std::shared_ptr<Color> RED;
        const std::shared_ptr<Color> BLACK;
        const std::shared_ptr<Color> WHITE;
        const std::shared_ptr<Color> BLUE;
        const std::shared_ptr<Color> GREEN;
        const std::shared_ptr<Color> CYAN;
        const std::shared_ptr<Color> MAGENTA;
        const std::shared_ptr<Color> YELLOW;
    public:
        ColorUtil();
		std::shared_ptr<Color> decode(const std::string &string);
	};
}
